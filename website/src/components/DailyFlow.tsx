import { FileText, Folder, HardDrive } from "lucide-react";
import { RevealGroup } from "@/components/RevealGroup";
import { FLOW_STEPS } from "@/data/site";

export function DailyFlow() {
  return (
    <section className="flow-section" aria-labelledby="flow-heading">
      <div className="container">
        <div className="flow-heading">
          <h2 id="flow-heading" className="section-serif">
            Mounted in Four Simple Steps
          </h2>
          <p>
            One-time setup takes about four minutes. After that, just click Mount and drag files
            like any normal drive.
          </p>
        </div>

        <div className="flow-grid">
          <RevealGroup className="flow-visual">
            <div className="finder-mock">
              <div className="finder-mock-head">
                <span className="mono">Locations</span>
                <span className="status-pill">macFUSE 5</span>
              </div>
              <div className="finder-list">
                <div className="finder-item">
                  <span className="finder-item-left">
                    <HardDrive size={15} aria-hidden="true" />
                    Macintosh HD
                  </span>
                  <span className="mono">Local</span>
                </div>
                <div className="finder-item is-selected">
                  <span className="finder-item-left">
                    <Folder size={15} aria-hidden="true" />
                    TelegramDrive
                  </span>
                  <span className="status-pill">Mounted</span>
                </div>
                <div className="finder-item">
                  <span className="finder-item-left">
                    <FileText size={15} aria-hidden="true" />
                    Documents/Notes.pdf
                  </span>
                  <span className="mono">Cached</span>
                </div>
                <div className="finder-item">
                  <span className="finder-item-left">
                    <Folder size={15} aria-hidden="true" />
                    Projects/TGDrive
                  </span>
                  <span className="mono">Synced</span>
                </div>
              </div>
            </div>
          </RevealGroup>

          <RevealGroup>
            <ol className="flow-steps">
              {FLOW_STEPS.map((step) => (
                <li key={step.num} className="flow-step">
                  <span className="flow-node mono">{step.num}</span>
                  <div>
                    <h3>{step.title}</h3>
                    <p>{step.desc}</p>
                  </div>
                  <span className="flow-step-tag mono">{step.tag}</span>
                </li>
              ))}
            </ol>
          </RevealGroup>
        </div>
      </div>
    </section>
  );
}
