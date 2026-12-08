# DESIGN.md - CloudFlow

## Context (from discovery)

- Artifact type: Operational dashboard and live data-structure workbench (7 views: Dashboard, Submit, Incoming Queue, Priority Scheduler + SVG Max Heap, Workers, Hash Registry, History)
- Positioning: Technical / utilitarian control-room instrumentation for interactive simulation and live CS demonstrations
- Audience: Engineers, instructors, and students inspecting scheduling decisions and C++17 data structure internals | Primary action: Advance jobs cleanly through Queue -> Max Heap -> Workers -> History while inspecting live structure state
- Adjectives: precise, mechanical, legible, unembellished
- Visual word translations:
  - precise -> 2px sharp corners, hairline 1px structural rules, tabular numerals everywhere, right-aligned numeric columns
  - mechanical -> recessed telemetry readouts, schematic bus-style queue/list chains, crisp 100-150ms eased state transitions
  - legible -> high-contrast off-white on charcoal (dark) and graphite on concrete paper (light) with a projector-ready light toggle
  - unembellished -> zero radial glows, zero decorative gradients, zero stacked border+shadow cards
- Aesthetic essence (3 words): exact, industrial, instrumented
- Single-minded proposition: Every queue slot, heap node, worker tick, and hash bucket reads like a calibrated dispatch console rather than a generic SaaS template.
- Archetype (optional): Sage / Engineer
- References: admire aviation flight-strip boards, Datadog/Grafana operational restraint, Linear keyboard-first speed; avoid generic dark SaaS dashboards (#080b11 + indigo/violet glow + rounded blurred cards)
- Mode: Dark default (control-room telemetry) with explicit Light toggle (flight-strip board for bright projectors) | Density: Dense, zoned by hairline rules
- Constraints: Zero Node/build step (vanilla HTML/CSS/JS served directly by C++17 cpp-httplib), WCAG 2.2 AA contrast in both modes, all existing element IDs and REST API bindings preserved

## Aesthetic

- Direction: Industrial Dispatch (bespoke aviation/control-panel telemetry + flight-strip light sibling)
- Defining trait: Hairline-ruled telemetry deck with 2px sharp edges and surface-lightness steps, replacing floating rounded cards and glowing shadows
- Signature move: Continuous 6-cell hairline-divided Telemetry Strip across the top of the dashboard paired with schematic bus-node chains and a 2px safety-amber channel bar on active navigation and the Max Heap root

## Typography

- Display: "Barlow Condensed" | source: Google Fonts (fallback: "DIN Condensed", sans-serif) | license: OFL
- Body: "IBM Plex Sans" | source: Google Fonts (fallback: "Segoe UI", sans-serif) | license: OFL
- Mono: "IBM Plex Mono" | source: Google Fonts (fallback: ui-monospace, monospace) | license: OFL
- Scale: ratio 1.125 (Major Second, deliberate for dense operational telemetry), base 16px (`14px` dense operational UI, `12px` caption floor)

| step | size | line-height | use |
| --- | --- | --- | --- |
| display | 28px (1.75rem) | 1.1 | telemetry strip figures |
| h1 | 22px (1.375rem) | 1.2 | view title |
| h2 | 15px (0.9375rem) | 1.3 | panel header |
| body | 14px (0.875rem) | 1.5 | controls, descriptions, table text |
| small | 12px (0.75rem) | 1.4 | metadata, column headers, schematic labels |

- Weights: 400 / 500 / 600 / 700 (never shift font-weight on hover/active) | Measure: 65ch max on prose hints | Tracking notes: `-0.01em` on Barlow Condensed numerals/headings, `+0.06em` on uppercase telemetry labels

## Color

- Strategy: Transposed from `../gdgoc/src/app/globals.css` (Material Design 3 Slate + Amber Gold palette, keeping accents outside the indigo/violet 250-320 band). Dark mode uses `gdgoc` slate surfaces (`#0b0f19` -> `#0f172a` -> `#1e293b` -> `#334155`) with amber gold `#fbbf24` / `#451a03`; Light mode uses `gdgoc` cool paper/slate (`#f1f5f9` -> `#fdfcff` -> `#e2e8f0`) with `#b45309` (`gdgoc` `--primary-hover`, 4.91:1 AA contrast) and `#fdfcff`.
- Distribution: 60 neutral slate canvas/surfaces / 30 structural chrome & typography / 10 amber-gold accent + semantic signals (`emerald`, `amber`, `rose`, `sky`)
- Palette (Dark default -> OKLCH | hex):
  - bg: oklch(0.170 0.022 267.3) | #0b0f19
  - surface: oklch(0.208 0.040 265.8) | #0f172a
  - surface-2: oklch(0.279 0.037 260.0) | #1e293b
  - fg: oklch(0.984 0.003 247.9) | #f8fafc
  - muted: oklch(0.711 0.035 256.8) | #94a3b8
  - border: oklch(0.319 0.042 259.8) | #263348
  - border-strong: oklch(0.413 0.049 258.7) | #3b4c66
  - accent: oklch(0.837 0.164 84.4) | #fbbf24
  - accent-fg: oklch(0.279 0.074 45.6) | #451a03
  - success: oklch(0.773 0.153 163.2) | #34d399
  - warning: oklch(0.837 0.164 84.4) | #fbbf24
  - error: oklch(0.719 0.169 13.4) | #fb7185
  - info: oklch(0.754 0.139 232.7) | #38bdf8
- Light mode overrides (`[data-theme="light"]`, Flight Strip):
  - bg: oklch(0.968 0.007 247.9) | #f1f5f9
  - surface: oklch(0.993 0.004 301.4) | #fdfcff
  - surface-2: oklch(0.929 0.013 255.5) | #e2e8f0
  - fg: oklch(0.208 0.040 265.8) | #0f172a
  - muted: oklch(0.446 0.037 257.3) | #475569
  - border: oklch(0.869 0.020 252.9) | #cbd5e1
  - border-strong: oklch(0.711 0.035 256.8) | #94a3b8
  - accent: oklch(0.555 0.146 49.0) | #b45309
  - accent-fg: oklch(0.993 0.004 301.4) | #fdfcff
  - success: oklch(0.508 0.105 165.6) | #047857
  - warning: oklch(0.555 0.146 49.0) | #b45309
  - error: oklch(0.514 0.198 16.9) | #be123c
  - info: oklch(0.500 0.119 242.7) | #0369a1

## Spacing, radius, shadow

- Spacing base: 4px, scale: `4, 8, 12, 16, 24, 32` (`--space-1` through `--space-6`)
- Radius: 2 values max — `--radius: 2px` (panels, inputs, buttons, nodes, badges) and `--radius-pill: 999px` (reserved solely for compact live indicator if needed, otherwise `2px` throughout)
- Shadow approach: Defined edge ONLY (`1px solid var(--color-border)`, `box-shadow: none` on panels and cards; elevation in dark mode uses surface lightness steps; floating toasts use a tight crisp border + dark ambient drop)

## Layout and composition

- Grid: 248px fixed telemetry rail + fluid workspace (`minmax(0, 1fr)`), 12-column asymmetrical dashboard grid (8-col primary pipeline + active execution, 4-col worker availability + hash telemetry) below a full-width 6-cell joined Telemetry Strip
- Spacing rhythm: tight within instrument groups (`8px`–`12px`), generous between operational sections (`20px`–`24px`)
- Signature layout move: Continuous 6-cell Telemetry Strip with shared 1px vertical rules replacing 6 disconnected floating stat cards, plus asymmetric 8/4 operational split
- Density: dense | Scanning: F-pattern (critical totals & pipeline controls top-left)
- Responsive: desktop-first control desk, cleanly stacking to single column below `960px` with mobile-accessible sidebar wrap and >=36px–44px touch targets

## Components and states

- Button hierarchy: Primary solid (`--color-accent` fill, `--color-accent-fg` text, one per view), Secondary outlined (`--color-surface-2` + `--color-border-strong`), Tertiary quiet text (`Reset`, utility links), Destructive outlined (`Mark as failed` inside active worker slot). Full state matrix: rest, hover, active (`translateY(1px)`), focus (`box-shadow` 2px ring + offset), disabled (`0.42` opacity, no tooltip), loading text/state
- Inputs: explicit visible `<label>` above every field, native types (`number`, `range`), inline error feedback preserving user input
- Tables: left-aligned text/descriptions, right-aligned numeric columns (`#`, `Idx`, `Submission`, `Exec / left`, `Bucket`, `Priority`), `font-variant-numeric: tabular-nums`, subtle horizontal row dividers, sticky headers
- Overlays: toast stack bottom-right with click-to-dismiss and `aria-live="polite"`
- Empty / loading / error: instructive dashed-rule empty panels leading with the next concrete verb
- Focus ring: `box-shadow: 0 0 0 2px var(--color-bg), 0 0 0 4px var(--color-accent)` + `scroll-margin-top: 72px`

## Motion

- Duration scale: `--duration-instant: 100ms`, `--duration-fast: 150ms`, `--duration-normal: 200ms`
- Easing: `--ease-out: cubic-bezier(0.23, 1, 0.32, 1)`, `--ease-exit: cubic-bezier(0.4, 0, 1, 1)`
- What animates: `transform` and `opacity` only (plus crisp color hover states on non-layout properties); theme switch suppresses transitions via `.theme-switching *`; `@media (prefers-reduced-motion: no-preference)` gates motion; zero decorative pulse on static live dots

## Iconography

- Set: Custom unified technical SVG icons | grid: `24x24` | stroke: `1.75px` | caps/joins: `square` / `miter` (matching `2px` industrial geometry) | radius match: yes (`rx="1"` / sharp corners)

## Imagery and illustration

- Mode: Data visualizations only (SVG Max Heap binary tree, circular FIFO bus strip, separate-chaining bucket matrix, singly-linked-list chain)
- Avoid: gradient blobs, glowing orbs, decorative SVG mascots, grid-line wallpaper textures

## Dark mode

- Base bg: `oklch(0.170 0.022 267.3)` (`#0b0f19`) | fg: `oklch(0.984 0.003 247.9)` (`#f8fafc`) | elevation ramp: `0.170L -> 0.208L -> 0.279L -> 0.372L` (`#0b0f19 -> #0f172a -> #1e293b -> #334155`)
- Accent (dark): `oklch(0.837 0.164 84.4)` (`#fbbf24` amber gold with `#451a03` dark-amber text) | border: lighter than surface (`0.319L`)

## Accessibility

- Contrast: WCAG 2.2 AA verified in both Dark and Light modes (>=4.5:1 body/meta, >=3:1 UI borders/icons)
- Focus: visible 2px `box-shadow` ring, `scroll-margin-top` clears sticky topbar
- Keyboard: full Tab/Enter/Space operability, `r` refresh shortcut, theme toggle accessible button with `aria-pressed`
- Targets: `>= 34px` toolbar buttons, `>= 40px` nav & form controls
- Color independence: every status badge & heap root carries explicit text + geometric glyph; priority cells display numeric `P1`–`P10`

## Tokens (source of truth)

```css
:root {
  --font-display: "Barlow Condensed", "DIN Condensed", sans-serif;
  --font-body: "IBM Plex Sans", "Segoe UI", sans-serif;
  --font-mono: "IBM Plex Mono", ui-monospace, monospace;
  --radius: 2px;
  --color-bg: #0b0f19;
  --color-bg: oklch(0.170 0.022 267.3);
  --color-surface: #0f172a;
  --color-surface: oklch(0.208 0.040 265.8);
  --color-surface-2: #1e293b;
  --color-surface-2: oklch(0.279 0.037 260.0);
  --color-fg: #f8fafc;
  --color-fg: oklch(0.984 0.003 247.9);
  --color-muted: #94a3b8;
  --color-muted: oklch(0.711 0.035 256.8);
  --color-border: #263348;
  --color-border: oklch(0.319 0.042 259.8);
  --color-border-strong: #3b4c66;
  --color-border-strong: oklch(0.413 0.049 258.7);
  --color-accent: #fbbf24;
  --color-accent: oklch(0.837 0.164 84.4);
  --color-accent-fg: #451a03;
  --color-accent-fg: oklch(0.279 0.074 45.6);
}
```

- Adapter: Plain CSS custom properties in `frontend/css/style.css`

## Cards and surfaces

- Cards/surfaces: `1px solid var(--color-border)`, `box-shadow: none`, `border-radius: var(--radius)` (`2px`), `padding: 16px` | nesting: zero nested card-in-card boxes; sub-sections use hairline dividers or flat `surface-2` wells

## Slop audit

- Date: 2026-12-08 | Result: pass (0 tells remaining across `frontend-design-deslop` and `deslop-ui`)
- Notes: Verified against `frontend-design-deslop` (`references/slop-checklist.md`, `references/accessibility.md`) and `deslop-ui` (`reference/tells.md`). Removed all AI slop tells (Inter, `#080b11` radial spotlight glow, indigo-violet gradients, `14px` rounded border+shadow cards, decorative pulsing live dot, single-side accent bars on heap root/workers/toasts, reflexive uppercase microtext, Title/sentence casing mismatch, middot filler separators, and clause em dashes). Verified both Dark and Light modes meet WCAG 2.2 AA (`>= 4.91:1`) and rendered Desktop (`1440x900`) and Mobile (`390x844`) views in headless Chrome.

## Changelog

- 2026-12-08: Initial `DESIGN.md` created during Phase 0-3 of `frontend-design-deslop` (Industrial Dispatch direction, dark control-room default + light flight-strip toggle).
- 2026-12-08: Refactored `frontend/index.html`, `frontend/css/style.css`, `frontend/js/app.js`, and `frontend/assets/favicon.svg`; completed contrast & live-render slop audit.
- 2026-12-08: Updated color palette in `DESIGN.md`, `frontend/css/style.css`, and `frontend/assets/favicon.svg` to the Material Design 3 Slate + Amber Gold tokens from `../gdgoc/src/app/globals.css`.
- 2026-12-08: Installed `deslop-ui` globally and applied its Tier 1/copy refinements (sentence-case consistency, removed em dashes, middot fillers, single-side `border-top` accent bars, and non-badge `text-transform: uppercase`).
