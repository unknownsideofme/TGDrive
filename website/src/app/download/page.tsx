import type { Metadata } from "next";
import Link from "next/link";
import { AppleIcon } from "@/components/AppleIcon";
import { CodeRow } from "@/components/CodeRow";
import { RevealGroup } from "@/components/RevealGroup";
import { WindowsIcon } from "@/components/WindowsIcon";
import { getPlatforms, ISSUES_URL, QUARANTINE_COMMAND, SPECS } from "@/data/site";
import { getLatestRelease } from "@/lib/github-release";

export async function generateMetadata(): Promise<Metadata> {
  const release = await getLatestRelease();
  return {
    title: `Download TGDrive ${release.version} for macOS`,
    description: `Download TGDrive ${release.version} (.dmg) for macOS Apple Silicon with SHA-256 checksum fetched from GitHub Releases. Windows coming soon.`,
    alternates: {
      canonical: "/download/",
    },
    openGraph: {
      url: "/download/",
      title: `Download TGDrive ${release.version} for macOS`,
      description:
        "Direct GitHub Release download with verified SHA-256 checksum. Windows, Android, and iOS coming soon.",
      images: [{ url: "/assets/og-preview.png", width: 1200, height: 630, alt: "TGDrive" }],
    },
    twitter: {
      card: "summary_large_image",
      title: `Get TGDrive ${release.version} for macOS`,
      description: "Direct GitHub Release download with verified SHA-256 checksum.",
      images: ["/assets/og-preview.png"],
    },
  };
}

export default async function DownloadPage() {
  const release = await getLatestRelease();
  const platforms = getPlatforms(release.version);

  return (
    <>
      <section className="page-hero">
        <div className="container">
          <RevealGroup immediate>
            <span className="status-pill mono">Latest Release · {release.version}</span>
            <h1>Get TGDrive</h1>
            <p>
              Standalone Apple Silicon build. No git clone, Python, Homebrew, or compiler
              required—install macFUSE once and drag the app into Applications.
            </p>
          </RevealGroup>
        </div>
      </section>

      <section className="sub-section" aria-label="Download options">
        <div className="container">
          <RevealGroup>
            <div className="download-grid">
              <article className="panel-card panel-card-primary">
                <div className="panel-card-head">
                  <h2 className="panel-card-title">
                    <AppleIcon size={20} />
                    macOS (.dmg)
                  </h2>
                  <span className="status-pill mono">{release.version}</span>
                </div>
                <p>
                  Standalone Apple Silicon app (<code>TGDrive.app</code>) with an Applications drag
                  link. Size: <span className="mono">{release.dmg.sizeLabel}</span>.
                </p>
                <div className="btn-row">
                  <a
                    className="btn btn-dark"
                    href={release.dmg.url}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    <AppleIcon size={15} />
                    Download for macOS
                  </a>
                  <Link className="btn btn-ghost" href="/guide/">
                    How to Use
                  </Link>
                </div>
                {release.dmg.sha256 ? (
                  <CodeRow value={release.dmg.sha256} label="Copy SHA-256" isChecksum />
                ) : (
                  <p className="platform-note">
                    Checksum published on{" "}
                    <a href={release.tagUrl} target="_blank" rel="noopener noreferrer">
                      GitHub Releases
                    </a>
                    .
                  </p>
                )}
              </article>

              <article className="panel-card">
                <div className="panel-card-head">
                  <h2 className="panel-card-title">
                    <WindowsIcon size={19} />
                    Windows
                  </h2>
                  <span className="status-pill status-pill-soft">Coming soon</span>
                </div>
                <p>
                  Native Windows build powered by WinFsp and the same C++20 engine + SQLite core.
                  Follow milestone progress on GitHub.
                </p>
                <div className="btn-row">
                  <button className="btn btn-coming-soon" type="button" disabled>
                    <WindowsIcon size={15} />
                    Download for Windows
                  </button>
                  <a
                    className="btn btn-ghost"
                    href={ISSUES_URL}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    Track Progress
                  </a>
                </div>
                <p className="platform-note">Coming soon · Windows 10/11 (x64 &amp; ARM64)</p>
              </article>
            </div>

            <div className="callout" role="note">
              <strong>Do these two checks right after downloading:</strong> verify the SHA-256
              checksum matches above, and clear macOS quarantine once because{" "}
              <code>{release.version}</code> is ad-hoc signed (not yet notarized):
              <CodeRow value={QUARANTINE_COMMAND} label="Copy" />
            </div>

            <dl className="specs-row">
              {SPECS.map((spec) => (
                <div key={spec.label} className="spec-item">
                  <dt>{spec.label}</dt>
                  <dd>{spec.value}</dd>
                </div>
              ))}
            </dl>

            <div className="platforms-block">
              <h2>Platform Availability</h2>
              <div className="platforms-grid">
                {platforms.map((p) => (
                  <div key={p.name} className="spec-item platform-item">
                    <div className="platform-name">{p.name}</div>
                    <span className={"status-pill" + (p.live ? "" : " status-pill-soft")}>
                      {p.status}
                    </span>
                  </div>
                ))}
              </div>
              <p className="platform-note">
                Track Windows, Android, iOS, and Intel Mac progress on{" "}
                <a href={ISSUES_URL} target="_blank" rel="noopener noreferrer">
                  GitHub issues
                </a>
                .
              </p>
            </div>
          </RevealGroup>
        </div>
      </section>
    </>
  );
}
