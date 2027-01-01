import Link from "next/link";
import { Check } from "lucide-react";
import { AppleIcon } from "@/components/AppleIcon";
import { RevealGroup } from "@/components/RevealGroup";
import { getPlatforms, PRICING_LEFT_ITEMS } from "@/data/site";
import type { ReleaseInfo } from "@/lib/github-release";

export function DownloadSplit({ release }: { release: ReleaseInfo }) {
  const platforms = getPlatforms(release.version);
  const cardItems = [
    `${release.dmg.name} (${release.dmg.sizeLabel})`,
    "Windows (WinFsp build) — Coming soon",
    "SHA-256 checksum fetched from GitHub",
    "No Python, Homebrew, or git clone needed",
  ];

  return (
    <section className="pricing-section" aria-labelledby="download-split-heading">
      <div className="container pricing-grid">
        <RevealGroup>
          <span className="eyebrow-plain">Open Source · MIT License</span>
          <h2 id="download-split-heading" className="section-serif">
            Free Cloud Storage. Zero Monthly Bills.
          </h2>
          <ul className="pricing-checklist">
            {PRICING_LEFT_ITEMS.map((item) => (
              <li key={item}>
                <Check size={16} className="check-dot" aria-hidden="true" />
                <span>{item}</span>
              </li>
            ))}
          </ul>
          <div className="platform-pills" aria-label="Platform availability">
            {platforms.map((p) => (
              <span key={p.name} className={"platform-pill" + (p.live ? " is-live" : "")}>
                <strong>{p.name}</strong> · {p.status}
              </span>
            ))}
          </div>
        </RevealGroup>

        <RevealGroup>
          <div className="price-card">
            <div className="price-card-label">TGDrive {release.version} · Apple Silicon</div>
            <div className="price-amount">
              <span className="price-big mono">$0</span>
              <span className="price-unit">/mo</span>
            </div>
            <ul className="pricing-checklist">
              {cardItems.map((item) => (
                <li key={item}>
                  <Check size={16} className="check-dot" aria-hidden="true" />
                  <span>{item}</span>
                </li>
              ))}
            </ul>
            <a
              className="btn btn-teal btn-full"
              href={release.dmg.url}
              target="_blank"
              rel="noopener noreferrer"
            >
              <AppleIcon size={15} />
              Download .dmg ({release.version}) →
            </a>
            <div className="price-sub-row">
              Need checksums or Windows updates? <Link href="/download/">View download page</Link>
            </div>
          </div>
        </RevealGroup>
      </div>
    </section>
  );
}
