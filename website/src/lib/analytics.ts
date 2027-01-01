export const GA_MEASUREMENT_ID = process.env.NEXT_PUBLIC_GA_ID?.trim() || "";

const GA_ID_PATTERN = /^G-[A-Z0-9]{6,12}$/;

export function isValidGaId(id: string): boolean {
  return GA_ID_PATTERN.test(id);
}

declare global {
  interface Window {
    dataLayer?: unknown[];
    gtag?: (...args: unknown[]) => void;
  }
}

export type AnalyticsEventName =
  | "download_click"
  | "github_click"
  | "outbound_click"
  | "page_view";

export function trackEvent(
  name: AnalyticsEventName,
  params: Record<string, string | number | boolean> = {}
): void {
  if (typeof window === "undefined" || typeof window.gtag !== "function") return;
  window.gtag("event", name, params);
}
