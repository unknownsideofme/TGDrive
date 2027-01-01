"use client";

import type { ReactNode } from "react";
import { motion } from "framer-motion";
import { silk } from "@/lib/motion";

interface RevealGroupProps {
  children: ReactNode;
  className?: string;
  immediate?: boolean;
}

export function RevealGroup({ children, className = "", immediate = false }: RevealGroupProps) {
  return (
    <motion.div
      className={className || undefined}
      {...(immediate ? silk.entrance : silk.inView)}
    >
      {children}
    </motion.div>
  );
}
