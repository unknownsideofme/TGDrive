"use client";

import Link from "next/link";
import { motion } from "framer-motion";
import { OVERVIEW_ROWS } from "@/data/site";
import { silk } from "@/lib/motion";

export function OwnershipOverview() {
  const arcLength = 264;

  return (
    <section className="overview-section" aria-labelledby="overview-heading">
      <div className="container">
        <div className="overview-heading">
          <h2 id="overview-heading" className="section-serif">
            Free, Private, Built on Your Telegram.
          </h2>
          <p>
            No monthly storage bills, no ads, and no third-party servers between your Mac and your
            private channel.
          </p>
        </div>

        <motion.div className="overview-card" {...silk.inView}>
          <div>
            <div className="markers-head">
              <h3>Drive &amp; Privacy Overview</h3>
              <span>Verified locally</span>
            </div>

            <div className="markers-table-wrap">
              <table className="markers-table">
                <thead>
                  <tr>
                    <th scope="col">Check</th>
                    <th scope="col">TGDrive</th>
                    <th scope="col">Detail</th>
                    <th scope="col">Status</th>
                  </tr>
                </thead>
                <tbody>
                  {OVERVIEW_ROWS.map((row) => (
                    <tr key={row.metric}>
                      <td className="marker-name">{row.metric}</td>
                      <td className="mono">{row.result}</td>
                      <td>{row.baseline}</td>
                      <td>
                        <span className="status-pill">{row.status}</span>
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>

          <div className="gauge-panel">
            <h3>Data Ownership</h3>
            <p>Your files upload straight to a private Telegram channel you own.</p>

            <div className="gauge-wrap" role="img" aria-label="100 percent owned Telegram destination">
              <svg width="220" height="145" viewBox="0 0 220 145">
                <path
                  d="M 26 124 A 84 84 0 1 1 194 124"
                  fill="none"
                  stroke="#E2EAE6"
                  strokeWidth="14"
                  strokeLinecap="round"
                />
                <motion.path
                  d="M 26 124 A 84 84 0 1 1 194 124"
                  fill="none"
                  stroke="#5F8D8B"
                  strokeWidth="14"
                  strokeLinecap="round"
                  strokeDasharray={arcLength}
                  initial={{ strokeDashoffset: arcLength }}
                  whileInView={{ strokeDashoffset: 0 }}
                  viewport={{ once: true, amount: 0.3 }}
                  transition={{ duration: 0.95, ease: [0.22, 1, 0.36, 1] }}
                />
              </svg>
              <div className="gauge-readout">
                <span className="gauge-num mono">100%</span>
                <span className="gauge-cap">No sharing</span>
              </div>
            </div>

            <Link href="/guide/">Learn how it works →</Link>
            <div className="gauge-note">
              Note: standard Telegram channels are not end-to-end encrypted.
            </div>
          </div>
        </motion.div>
      </div>
    </section>
  );
}
