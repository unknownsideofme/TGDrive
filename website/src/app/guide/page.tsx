import type { Metadata } from "next";
import Link from "next/link";
import { CodeRow } from "@/components/CodeRow";
import { RevealGroup } from "@/components/RevealGroup";
import { StepCard } from "@/components/StepCard";
import { ISSUES_URL, QUARANTINE_COMMAND } from "@/data/site";
import { getLatestRelease } from "@/lib/github-release";

export const metadata: Metadata = {
  title: "How to Use TGDrive — 4-Step macOS Setup Guide",
  description:
    "Install macFUSE 5.x, get your Telegram API ID and API hash from my.telegram.org, and mount TGDrive in macOS Finder in four steps.",
  alternates: {
    canonical: "/guide/",
  },
  openGraph: {
    url: "/guide/",
    title: "How to Use TGDrive — 4-Step macOS Setup Guide",
    description:
      "Install macFUSE, grab your Telegram API credentials, and mount your private channel in Finder.",
    images: [{ url: "/assets/og-preview.png", width: 1200, height: 630, alt: "TGDrive" }],
  },
  twitter: {
    card: "summary_large_image",
    title: "How to Use TGDrive — 4-Step Setup",
    description:
      "Install macFUSE, grab your Telegram API credentials, and mount your private channel in Finder.",
    images: ["/assets/og-preview.png"],
  },
};

export default async function GuidePage() {
  const release = await getLatestRelease();

  return (
    <>
      <section className="page-hero">
        <div className="container">
          <RevealGroup immediate>
            <span className="status-pill mono">One-time setup · ~4 minutes</span>
            <h1>How to use TGDrive</h1>
            <p>
              Follow these four steps once. After setup, click <strong>Mount</strong> and TGDrive
              appears under <strong>Finder → Locations</strong>.
            </p>
          </RevealGroup>
        </div>
      </section>

      <section className="sub-section" aria-label="Setup steps">
        <div className="container">
          <RevealGroup>
            <ol className="steps-list">
              <StepCard number={1} title="Install macFUSE 5.x and turn on both extensions">
                <p>
                  Download macFUSE from{" "}
                  <a href="https://macfuse.github.io/" target="_blank" rel="noopener noreferrer">
                    macfuse.github.io
                  </a>{" "}
                  and install it. Then open{" "}
                  <strong>
                    System Settings → General → Login Items &amp; Extensions → File System
                    Extensions
                  </strong>{" "}
                  and turn on <strong>both</strong> toggles before mounting:
                </p>
                <ul>
                  <li>
                    <code>macFUSE</code>
                  </li>
                  <li>
                    <code>macFUSE (local)</code> — required so TGDrive shows in{" "}
                    <strong>Finder → Locations</strong>
                  </li>
                </ul>
              </StepCard>

              <StepCard number={2} title="Install TGDrive.app and clear quarantine once">
                <p>
                  Drag <code>TGDrive.app</code> from the{" "}
                  <Link href="/download/">downloaded disk image</Link> into{" "}
                  <code>Applications</code>. Because <code>{release.version}</code> is ad-hoc
                  signed, run this once in Terminal so macOS lets it launch:
                </p>
                <CodeRow value={QUARANTINE_COMMAND} label="Copy" />
              </StepCard>

              <StepCard number={3} title="Get your Telegram API ID and API Hash">
                <p>
                  Sign in to{" "}
                  <a href="https://my.telegram.org" target="_blank" rel="noopener noreferrer">
                    my.telegram.org
                  </a>{" "}
                  using your phone number with country code, enter the code sent to your Telegram
                  app, and open <strong>API development tools</strong>. Create an app named{" "}
                  <code>TGDrive</code> (Desktop) and copy:
                </p>
                <ul>
                  <li>
                    <strong>
                      App <code>api_id</code>
                    </strong>{" "}
                    (numeric)
                  </li>
                  <li>
                    <strong>
                      App <code>api_hash</code>
                    </strong>{" "}
                    — treat it like a password; never paste it in public chats.
                  </li>
                </ul>
              </StepCard>

              <StepCard number={4} title="Click Mount and pick your storage channel">
                <p>
                  Open <strong>TGDrive</strong>, click <strong>Mount</strong>, and enter your API
                  ID, API Hash, phone number (with country code), and Telegram login code (plus 2FA
                  password if enabled). Choose <strong>Default (<code>TG_DRIVE</code>)</strong> to
                  auto-create a private channel, or paste a custom group/channel ID:
                </p>
                <ul>
                  <li>
                    <strong>Telegram Web:</strong> copy the number after <code>#</code> in the URL
                    (e.g. <code>-1001234567890</code>).
                  </li>
                  <li>
                    <strong>Desktop / Mobile:</strong> copy a private message link (
                    <code>t.me/c/1234567890/5</code>) and prepend <code>-100</code>.
                  </li>
                </ul>
              </StepCard>
            </ol>

            <div className="compact-grid">
              <article className="panel-card">
                <h3>Day-to-day tips</h3>
                <p>
                  Use <strong>Mount</strong> to connect, <strong>Unmount</strong> to eject and stop
                  background services, and <strong>Status</strong> to check uploads and cache usage.
                  Zip folders containing <code>node_modules</code> or <code>.venv</code>{" "}
                  first—Telegram rate-limits thousands of tiny files.
                </p>
                <div className="btn-row">
                  <Link className="btn btn-teal" href="/download/">
                    Get the App
                  </Link>
                </div>
              </article>

              <article className="panel-card">
                <h3>Quick fixes</h3>
                <p>
                  <strong>Not showing in Finder?</strong> Confirm <code>macFUSE (local)</code> is
                  switched on in System Settings. <strong>Need to rotate credentials?</strong> Click{" "}
                  <strong>Reset Credentials</strong> in the app footer.{" "}
                  <strong>Symlinks missing on a new Mac?</strong> Symlinks stay local in SQLite and
                  are not synced to Telegram.
                </p>
                <div className="btn-row">
                  <a
                    className="btn btn-ghost"
                    href={ISSUES_URL}
                    target="_blank"
                    rel="noopener noreferrer"
                  >
                    Report an Issue
                  </a>
                </div>
              </article>
            </div>
          </RevealGroup>
        </div>
      </section>
    </>
  );
}
