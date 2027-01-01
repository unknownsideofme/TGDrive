import type { Metadata } from "next";
import Link from "next/link";
import { CodeRow } from "@/components/CodeRow";
import { RevealGroup } from "@/components/RevealGroup";
import { ISSUES_URL, PLATFORMS, RELEASE, SPECS } from "@/data/site";

export const metadata: Metadata = {
  title: `Get TGDrive — Download ${RELEASE.version} for macOS Apple Silicon`,
  description: `Download TGDrive ${RELEASE.version} (.dmg or .zip) for macOS Apple Silicon with SHA-256 checksums and macFUSE setup requirements.`,
  openGraph: {
    title: `Get TGDrive ${RELEASE.version} for macOS`,
    description:
      "Direct GitHub Release downloads with verified SHA-256 checksums. No Python, Homebrew, or compiler required.",
    images: [{ url: "/assets/og-preview.png", width: 1200, height: 630, alt: "TGDrive" }],
  },
  twitter: {
    card: "summary_large_image",
    title: `Get TGDrive ${RELEASE.version} for macOS`,
    description: "Direct GitHub Release downloads with verified SHA-256 checksums.",
    images: ["/assets/og-preview.png"],
  },
};

export default function DownloadPage() {
  return (
    <>
      <section className="page-hero">
        <div className="container">
          <RevealGroup immediate>
            <span className="status-pill mono">Latest Release · {RELEASE.version}</span>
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
                <h2>{RELEASE.dmg.label}</h2>
                <p>
                  Recommended. Includes <code>TGDrive.app</code>, an Applications drag link, and
                  quick setup notes. Size: <span className="mono">{RELEASE.dmg.size}</span>.
                </p>
                <div className="btn-row">
                  <a
                    className="btn btn-teal"
                    href={RELEASE.dmg.url}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    Download .dmg
                  </a>
                  <Link className="btn btn-ghost" href="/guide/">
                    How to Use
                  </Link>
                </div>
                <CodeRow value={RELEASE.dmg.sha256} label="Copy SHA-256" isChecksum />
              </article>

              <article className="panel-card">
                <h2>{RELEASE.zip.label}</h2>
                <p>
                  Same standalone <code>TGDrive.app</code> bundle packed cleanly without AppleDouble
                  clutter. Size: <span className="mono">{RELEASE.zip.size}</span>.
                </p>
                <div className="btn-row">
                  <a
                    className="btn btn-white"
                    href={RELEASE.zip.url}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    Download .zip
                  </a>
                  <a
                    className="btn btn-ghost"
                    href={RELEASE.tagUrl}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    Release Notes
                  </a>
                </div>
                <CodeRow value={RELEASE.zip.sha256} label="Copy SHA-256" isChecksum />
              </article>
            </div>

            <div className="callout" role="note">
              <strong>Do these two checks right after downloading:</strong> verify the SHA-256
              checksum matches above, and clear macOS quarantine once because{" "}
              <code>{RELEASE.version}</code> is ad-hoc signed (not yet notarized):
              <CodeRow value={RELEASE.quarantineCommand} label="Copy" />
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
                {PLATFORMS.map((p) => (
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
