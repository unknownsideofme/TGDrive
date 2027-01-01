import type { Transition } from "framer-motion";

/**
 * Single product personality seed: "Silk"
 * Smooth, composed, continuous easing matching the warm obsidian editorial aesthetic.
 */
const SILK_EASE = [0.22, 1, 0.36, 1] as const;

export const silk = {
  entrance: {
    initial: { opacity: 0, y: 18 },
    animate: { opacity: 1, y: 0 },
    transition: { duration: 0.6, ease: SILK_EASE } satisfies Transition,
  },
  inView: {
    initial: { opacity: 0, y: 20 },
    whileInView: { opacity: 1, y: 0 },
    viewport: { once: true, amount: 0.14 },
    transition: { duration: 0.62, ease: SILK_EASE } satisfies Transition,
  },
  swap: {
    initial: { opacity: 0, y: 8 },
    animate: { opacity: 1, y: 0 },
    exit: { opacity: 0, y: -6 },
    transition: { duration: 0.26, ease: SILK_EASE } satisfies Transition,
  },
  hover: {
    whileHover: { y: -2 },
    transition: { duration: 0.22, ease: SILK_EASE } satisfies Transition,
  },
  press: {
    whileTap: { scale: 0.98 },
    transition: { duration: 0.12, ease: SILK_EASE } satisfies Transition,
  },
  layout: {
    type: "spring" as const,
    stiffness: 380,
    damping: 36,
    mass: 0.85,
  } satisfies Transition,
};
