"use client";

import { useEffect } from "react";
import { usePathname } from "next/navigation";
import Script from "next/script";
import { GA_MEASUREMENT_ID, isValidGaId, trackEvent } from "@/lib/analytics";

/**
 * Opt-in GA4 integration with Consent Mode v2 defaulting to "denied".
 * Renders nothing and loads zero third-party scripts unless NEXT_PUBLIC_GA_ID
 * is explicitly set at build time to a valid G-XXXXXXXXXX ID.
 */
export function Analytics() {
  const pathname = usePathname();
  const enabled = isValidGaId(GA_MEASUREMENT_ID);

  useEffect(() => {
    if (!enabled || !pathname) return;
    trackEvent("page_view", { page_path: pathname });
  }, [enabled, pathname]);

  useEffect(() => {
    if (!enabled) return;

    const onClick = (event: MouseEvent) => {
      const target = event.target;
      if (!(target instanceof Element)) return;
      const anchor = target.closest("a[href]");
      if (!(anchor instanceof HTMLAnchorElement)) return;

      const href = anchor.getAttribute("href") || "";
      if (!href || href.startsWith("#")) return;

      try {
        const url = new URL(href, window.location.origin);
        if (url.origin === window.location.origin) return;

        if (url.pathname.toLowerCase().endsWith(".dmg") || href.includes("/releases/download/")) {
          trackEvent("download_click", {
            link_url: url.href,
            link_text: (anchor.textContent || "").trim().slice(0, 80),
          });
        } else if (url.hostname === "github.com") {
          trackEvent("github_click", {
            link_url: url.href,
            link_text: (anchor.textContent || "").trim().slice(0, 80),
          });
        } else {
          trackEvent("outbound_click", {
            link_url: url.href,
            link_domain: url.hostname,
          });
        }
      } catch {
        // Ignore malformed href values
      }
    };

    document.addEventListener("click", onClick);
    return () => document.removeEventListener("click", onClick);
  }, [enabled]);

  if (!enabled) return null;

  return (
    <>
      <Script
        src={`https://www.googletagmanager.com/gtag/js?id=${encodeURIComponent(GA_MEASUREMENT_ID)}`}
        strategy="afterInteractive"
      />
      <Script id="ga4-consent-init" strategy="afterInteractive">
        {`window.dataLayer=window.dataLayer||[];function gtag(){dataLayer.push(arguments);}gtag('consent','default',{ad_storage:'denied',ad_user_data:'denied',ad_personalization:'denied',analytics_storage:'denied'});gtag('js',new Date());gtag('config','${GA_MEASUREMENT_ID}',{anonymize_ip:true,send_page_view:false});`}
      </Script>
    </>
  );
}
