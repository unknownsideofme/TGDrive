import type { Metadata } from "next";
import Link from "next/link";
import { AppleIcon } from "@/components/AppleIcon";
import { CodeRow } from "@/components/CodeRow";
import { RevealGroup } from "@/components/RevealGroup";
import { getPlatforms, ISSUES_URL, QUARANTINE_COMMAND, SPECS } from "@/data/site";
import { getLatestRelease } from "@/lib/github-release";

export async function generateMetadata(): Promise<Metadata> {
  const release = await getLatestRelease();
  return {
    title: `Get TGDrive — Download ${release.version} for macOS Apple Silicon`,
    description: `Download TGDrive ${release.version} (.dmg or .zip) for macOS Apple Silicon with SHA-256 checksums fetched directly from GitHub Releases.`,
    openGraph: {
      title: `Get TGDrive ${release.version} for macOS`,
      description:
        "Direct GitHub Release downloads with verified SHA-256 checksums. No Python, Homebrew, or compiler required.",
      images: [{ url: "/assets/og-preview.png", width: 1200, height: 630, alt: "TGDrive" }],
    },
    twitter: {
      card: "summary_large_image",
      title: `Get TGDrive ${release.version} for macOS`,
      description: "Direct GitHub Release downloads with verified SHA-256 checksums.",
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
                <h2>{release.dmg.label}</h2>
                <p>
                  Recommended. Includes <code>TGDrive.app</code>, an Applications drag link, and
                  quick setup notes. Size: <span className="mono">{release.dmg.sizeLabel}</span>.
                </p>
                <div className="btn-row">
                  <a
                    className="btn btn-teal"
                    href={release.dmg.url}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    <AppleIcon size={15} />
                    Download .dmg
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
                <h2>{release.zip.label}</h2>
                <p>
                  Same standalone <code>TGDrive.app</code> bundle packed cleanly without AppleDouble
                  clutter. Size: <span className="mono">{release.zip.sizeLabel}</span>.
                </p>
                <div className="btn-row">
                  <a
                    className="btn btn-white"
                    href={release.zip.url}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    Download .zip
                  </a>
                  <a
                    className="btn btn-ghost"
                    href={release.tagUrl}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    Release Notes
                  </a>
                </div>
                {release.zip.sha256 ? (
                  <CodeRow value={release.zip.sha256} label="Copy SHA-256" isChecksum />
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
