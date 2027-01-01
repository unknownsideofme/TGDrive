"use client";

import { useEffect, useRef, useState } from "react";
import { motion } from "framer-motion";
import { Check, Copy } from "lucide-react";
import { copyTextToClipboard } from "@/lib/clipboard";
import { silk } from "@/lib/motion";

interface CopyButtonProps {
  value: string;
  label?: string;
}

export function CopyButton({ value, label = "Copy" }: CopyButtonProps) {
  const [status, setStatus] = useState<"idle" | "copied" | "failed">("idle");
  const timerRef = useRef<ReturnType<typeof setTimeout> | null>(null);

  useEffect(() => {
    return () => {
      if (timerRef.current) clearTimeout(timerRef.current);
    };
  }, []);

  const handleClick = async () => {
    if (timerRef.current) clearTimeout(timerRef.current);
    try {
      await copyTextToClipboard(value);
      setStatus("copied");
    } catch {
      setStatus("failed");
    }
    timerRef.current = setTimeout(() => setStatus("idle"), 1600);
  };

  const buttonText =
    status === "copied" ? "Copied" : status === "failed" ? "Copy failed" : label;

  return (
    <motion.button
      className="btn btn-teal btn-sm"
      type="button"
      onClick={handleClick}
      aria-live="polite"
      {...silk.press}
    >
      {status === "copied" ? <Check size={14} aria-hidden="true" /> : <Copy size={14} aria-hidden="true" />}
      {buttonText}
    </motion.button>
  );
}
