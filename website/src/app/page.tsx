import Link from "next/link";
import { AppleIcon } from "@/components/AppleIcon";
import { ArchitectureCapsule } from "@/components/ArchitectureCapsule";
import { DailyFlow } from "@/components/DailyFlow";
import { DownloadSplit } from "@/components/DownloadSplit";
import { HeroStage } from "@/components/HeroStage";
import { JsonLd } from "@/components/JsonLd";
import { OwnershipOverview } from "@/components/OwnershipOverview";
import { ProductHuntBadge } from "@/components/ProductHuntBadge";
import { RevealGroup } from "@/components/RevealGroup";
import { REPO_URL, SITE_URL } from "@/data/site";
import { getLatestRelease } from "@/lib/github-release";

export default async function HomePage() {
  const release = await getLatestRelease();
  const structuredData = {
    "@context": "https://schema.org",
    "@type": "SoftwareApplication",
    name: "TGDrive",
    alternateName: "TelegramDrive",
    description:
      "Open-source macOS virtual cloud filesystem that mounts a private Telegram channel directly in macOS Finder.",
    url: `${SITE_URL}/`,
    downloadUrl: release.dmg.url,
    softwareVersion: release.version.replace(/^v/, ""),
    operatingSystem: "macOS 14 or newer (Apple Silicon)",
    applicationCategory: "UtilitiesApplication",
    license: "https://opensource.org/licenses/MIT",
    codeRepository: REPO_URL,
    image: `${SITE_URL}/assets/og-preview.png`,
    fileSize: release.dmg.sizeLabel,
    offers: {
      "@type": "Offer",
      price: "0",
      priceCurrency: "USD",
    },
  };

  return (
    <>
      <JsonLd data={structuredData} />
      <section className="hero">
        <div className="container">
          <div className="hero-inner">
            <RevealGroup immediate>
              <h1 className="hero-title">
                Your Telegram,
                <br />
                Mounted in Finder.
              </h1>
              <p className="hero-sub">
                Free cloud storage. Zero ads. Your files stay inside your own private Telegram
                channel—never shared, never billed.
              </p>
              <div className="btn-row btn-row-center">
                <Link className="btn btn-dark" href="/download/">
                  <AppleIcon size={16} />
                  Download for macOS
                </Link>
                <Link className="btn btn-ghost" href="/guide/">
                  How to Use
                </Link>
              </div>
              <p className="hero-platform-note">
                Coming soon for Windows and mobile devices (Android &amp; iOS).
              </p>
              <ProductHuntBadge className="ph-badge-hero" />
            </RevealGroup>
          </div>

          <HeroStage />

          <div className="hero-foot-strip">
            <div>
              <strong>Free Cloud Storage</strong>
              Stored only in your private Telegram.
            </div>
            <span className="mit-badge mono">{release.version} · MIT</span>
          </div>
        </div>
      </section>

      <OwnershipOverview />

      <ArchitectureCapsule />

      <DailyFlow />

      <DownloadSplit release={release} />

      <section className="quote-section" aria-label="Product philosophy">
        <div className="container">
          <RevealGroup>
            <figure className="quote-block">
              <blockquote>
                It acts like a normal folder in Finder—because your files should feel close, not
                buried inside a chat thread.
              </blockquote>
              <figcaption>
                C++20 filesystem engine · SQLite v5 metadata · Isolated Telethon service
              </figcaption>
            </figure>
            <ProductHuntBadge className="ph-badge-bottom" />
          </RevealGroup>
        </div>
      </section>
    </>
  );
}
