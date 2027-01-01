import Link from "next/link";
import { Check } from "lucide-react";
import { RevealGroup } from "@/components/RevealGroup";
import { PLATFORMS, PRICING_CARD_ITEMS, PRICING_LEFT_ITEMS, RELEASE } from "@/data/site";

export function DownloadSplit() {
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
            {PLATFORMS.map((p) => (
              <span key={p.name} className={"platform-pill" + (p.live ? " is-live" : "")}>
                <strong>{p.name}</strong> · {p.status}
              </span>
            ))}
          </div>
        </RevealGroup>

        <RevealGroup>
          <div className="price-card">
            <div className="price-card-label">TGDrive {RELEASE.version} · Apple Silicon</div>
            <div className="price-amount">
              <span className="price-big mono">$0</span>
              <span className="price-unit">/mo</span>
            </div>
            <ul className="pricing-checklist">
              {PRICING_CARD_ITEMS.map((item) => (
                <li key={item}>
                  <Check size={16} className="check-dot" aria-hidden="true" />
                  <span>{item}</span>
                </li>
              ))}
            </ul>
            <a
              className="btn btn-teal btn-full"
              href={RELEASE.dmg.url}
              target="_blank"
              rel="noopener noreferrer"
            >
              Download .dmg ({RELEASE.version}) →
            </a>
            <div className="price-sub-row">
              Need checksums or .zip? <Link href="/download/">View all downloads</Link>
            </div>
          </div>
        </RevealGroup>
      </div>
    </section>
  );
}
