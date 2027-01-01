"use client";

import { useState } from "react";
import Link from "next/link";
import { motion } from "framer-motion";
import { ARCH_LAYERS } from "@/data/site";
import { silk } from "@/lib/motion";

export function ArchitectureCapsule() {
  const [activeId, setActiveId] = useState<string>(ARCH_LAYERS[0].id);
  const leftNotes = ARCH_LAYERS.filter((l) => l.side === "left");
  const rightNotes = ARCH_LAYERS.filter((l) => l.side === "right");

  return (
    <section id="architecture" className="arch-section" aria-labelledby="arch-heading">
      <div className="container arch-grid">
        <motion.div {...silk.inView}>
          <span className="eyebrow-plain">Inside TGDrive</span>
          <h2 id="arch-heading" className="section-serif">
            Built to Stay Out of Your Way.
          </h2>
          <p className="section-copy">
            Four clean layers keep Finder responsive while Telegram stores the bytes. Rename a
            folder or browse files offline without waiting on the network.
          </p>
          <div className="btn-row">
            <Link className="btn btn-teal" href="/download/">
              Get the App
            </Link>
          </div>
        </motion.div>

        <motion.div className="stack-stage" {...silk.inView}>
          <div className="stack-notes">
            {leftNotes.map((layer) => (
              <button
                key={layer.id}
                type="button"
                className={`stack-note${activeId === layer.id ? " is-active" : ""}`}
                onClick={() => setActiveId(layer.id)}
              >
                <strong>{layer.title}</strong>
                <span>{layer.detail}</span>
              </button>
            ))}
          </div>

          <div className="capsule-shell" role="tablist" aria-label="Architecture layers">
            <div className="capsule-core">
              {ARCH_LAYERS.map((layer) => (
                <button
                  key={layer.id}
                  type="button"
                  role="tab"
                  aria-selected={activeId === layer.id}
                  className={`capsule-seg ${layer.segClass}${activeId === layer.id ? " is-active" : ""}`}
                  onClick={() => setActiveId(layer.id)}
                >
                  {layer.short}
                </button>
              ))}
            </div>
          </div>

          <div className="stack-notes">
            {rightNotes.map((layer) => (
              <button
                key={layer.id}
                type="button"
                className={`stack-note stack-note-right${activeId === layer.id ? " is-active" : ""}`}
                onClick={() => setActiveId(layer.id)}
              >
                <strong>{layer.title}</strong>
                <span>{layer.detail}</span>
              </button>
            ))}
          </div>
        </motion.div>
      </div>
    </section>
  );
}
