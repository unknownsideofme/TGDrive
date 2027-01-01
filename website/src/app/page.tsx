import Link from "next/link";
import { AppleIcon } from "@/components/AppleIcon";
import { ArchitectureCapsule } from "@/components/ArchitectureCapsule";
import { DailyFlow } from "@/components/DailyFlow";
import { DownloadSplit } from "@/components/DownloadSplit";
import { HeroStage } from "@/components/HeroStage";
import { OwnershipOverview } from "@/components/OwnershipOverview";
import { RevealGroup } from "@/components/RevealGroup";
import { getLatestRelease } from "@/lib/github-release";

export default async function HomePage() {
  const release = await getLatestRelease();

  return (
    <>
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
          </RevealGroup>
        </div>
      </section>
    </>
  );
}
