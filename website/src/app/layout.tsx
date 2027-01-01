import type { Metadata, Viewport } from "next";
import type { ReactNode } from "react";
import { Inter, JetBrains_Mono, Newsreader } from "next/font/google";
import { MotionShell } from "@/components/MotionShell";
import { SiteFooter } from "@/components/SiteFooter";
import { SiteHeader } from "@/components/SiteHeader";
import { getLatestRelease } from "@/lib/github-release";
import "@/styles/tokens.css";
import "@/styles/globals.css";

const inter = Inter({
  subsets: ["latin"],
  weight: ["400", "500", "600", "700"],
  variable: "--font-sans",
  display: "swap",
});

const newsreader = Newsreader({
  subsets: ["latin"],
  weight: ["400", "500", "600"],
  variable: "--font-serif",
  display: "swap",
});

const jetbrainsMono = JetBrains_Mono({
  subsets: ["latin"],
  weight: ["400", "500", "600"],
  variable: "--font-mono",
  display: "swap",
});

const fontVars = `${inter.variable} ${newsreader.variable} ${jetbrainsMono.variable}`;

export const metadata: Metadata = {
  metadataBase: new URL("https://unknownsideofme.github.io"),
  title: {
    default: "TGDrive — Free cloud storage mounted in macOS Finder",
    template: "%s — TGDrive",
  },
  description:
    "Mount a private Telegram channel as a normal drive in macOS Finder. Free cloud storage, zero ads, and your files stay in your Telegram only.",
  openGraph: {
    type: "website",
    title: "TGDrive — Free cloud storage mounted in Finder",
    description:
      "Free cloud storage, no ads, and your files stay inside your own private Telegram channel.",
    images: [{ url: "/assets/og-preview.png", width: 1200, height: 630, alt: "TGDrive" }],
  },
  twitter: {
    card: "summary_large_image",
    title: "TGDrive — Free cloud storage mounted in Finder",
    description:
      "Free cloud storage, no ads, and your files stay inside your own private Telegram channel.",
    images: ["/assets/og-preview.png"],
  },
  icons: {
    icon: [{ url: "/assets/tgdrive-icon.svg", type: "image/svg+xml" }],
  },
  referrer: "strict-origin-when-cross-origin",
};

export const viewport: Viewport = {
  themeColor: "#D5E2DE",
  width: "device-width",
  initialScale: 1,
};

export default async function RootLayout({ children }: { children: ReactNode }) {
  const release = await getLatestRelease();

  return (
    <html lang="en" className={fontVars}>
      <body>
        <MotionShell>
          <a className="skip-link" href="#main">
            Skip to content
          </a>
          <SiteHeader version={release.version} />
          <main id="main">{children}</main>
          <SiteFooter />
        </MotionShell>
      </body>
    </html>
  );
}
