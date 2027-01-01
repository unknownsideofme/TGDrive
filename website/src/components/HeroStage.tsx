"use client";

import { motion } from "framer-motion";
import { Folder } from "lucide-react";
import { HERO_FOLDERS } from "@/data/site";
import { silk } from "@/lib/motion";

export function HeroStage() {
  return (
    <motion.div className="hero-stage" {...silk.entrance}>
      <div className="hero-drive-card">
        <div className="hero-drive-bar">
          <div className="win-dots" aria-hidden="true">
            <span className="win-dot win-dot-sage" />
            <span className="win-dot" />
            <span className="win-dot" />
          </div>
          <span className="hero-drive-label mono">Finder → Locations → TelegramDrive</span>
          <span className="status-pill">Mounted</span>
        </div>

        <div className="hero-drive-body">
          {HERO_FOLDERS.map((folder) => (
            <div key={folder.name} className="drive-folder-row">
              <div className="drive-folder-left">
                <span className="folder-icon-wrap" aria-hidden="true">
                  <Folder size={15} />
                </span>
                <div>
                  <div>{folder.name}</div>
                  <div className="mono drive-folder-detail">
                    {folder.detail}
                  </div>
                </div>
              </div>
              <span className={`status-pill${folder.status === "On-demand" ? " status-pill-soft" : ""}`}>
                {folder.status}
              </span>
            </div>
          ))}
        </div>
      </div>

      <div className="hero-app-card" aria-label="TGDrive status card preview">
        <div className="hero-app-greeting">TGDrive</div>
        <div className="hero-app-sub">Private channel ready</div>
        <div className="hero-ring">
          <div className="hero-ring-inner">
            <img src="/assets/tgdrive-icon.svg" alt="TGDrive icon" width={34} height={34} />
          </div>
        </div>
        <div className="mono hero-app-path">
          ~/TelegramDrive
        </div>
        <div className="hero-app-actions" aria-hidden="true">
          <span className="mini-pill">Mount</span>
          <span className="mini-pill mini-pill-active">Unmount</span>
          <span className="mini-pill">Status</span>
        </div>
      </div>
    </motion.div>
  );
}
