# DESIGN.md - CloudFlow

## Context (from discovery)

- Artifact type: Interactive cloud job scheduler workbench and CS data-structure visualizer (7 views: Dashboard, Submit a job, Incoming queue, Priority scheduler + SVG Max Heap, Workers, Job registry, Job history)
- Positioning: Approachable, human-readable engineering workbench built for learning, exploring, and demonstrating how core C++17 data structures cooperate in real time
- Audience: Students, instructors, evaluators, and engineers inspecting live scheduling behavior | Primary action: Submit jobs and step them transparently through FIFO Queue -> Max Heap -> Workers -> Linked List History while understanding what happens at every stage
- Adjectives: warm, clear, grounded, descriptive
- Visual word translations:
  - warm -> alabaster paper canvas (`#f8f6f2`), warm charcoal ink (`#1f1c18`), deep spruce green accent (`#166a54`), soft `6px` corners
  - clear -> plain-English view descriptions, dynamic next-step guidance banner, sentence-case labels, clickable pipeline stages
  - grounded -> flat hairline-ruled sections with zero nested card-in-card clutter, zero decorative glows or gradients
  - descriptive -> human priority names (`Low`, `Normal`, `High`, `Critical`), explicit lifecycle step numbers (`1.`, `2.`, `3.`), legends on every data-structure visualization
- Aesthetic essence (3 words): warm, legible, instructive
- Single-minded proposition: Every data structure in CloudFlow explains itself in plain English while showing live C++17 state cleanly, without robotic jargon or generic dark-SaaS clutter.
- Mode: Light default (warm editorial paper for effortless reading and classroom projection) with explicit Dark mode toggle (warm charcoal ink studio) | Density: Balanced, breathable prose headers over structured data views
- Constraints: Zero Node/build step (vanilla HTML/CSS/JS served directly by C++17 cpp-httplib), WCAG 2.2 AA contrast in both modes, all existing element IDs and REST API bindings preserved

## Aesthetic

- Direction: Warm Editorial Workbench (paper-and-ink light default with warm-charcoal dark sibling)
- Defining trait: Humanist serif display headings (`Fraunces`) paired with clean sans-serif body (`Plus Jakarta Sans`) and flat hairline-divided data surfaces, replacing cold industrial darkness and nested boxes
- Signature move: Interactive Job Lifecycle pipeline with clickable stages paired with a live, plain-English Next Step guide that adapts to the backend state in real time

## Typography

- Display: "Fraunces" | source: Google Fonts (fallback: Georgia, serif) | license: OFL
- Body: "Plus Jakarta Sans" | source: Google Fonts (fallback: "Segoe UI", sans-serif) | license: OFL
- Mono: "JetBrains Mono" | source: Google Fonts (fallback: ui-monospace, monospace) | license: OFL
- Scale: ratio 1.2 (Minor Third), base 16px (`14px` dense tables/controls, `12px` caption floor)

| step | size | line-height | use |
| --- | --- | --- | --- |
| display | 28px (1.75rem) | 1.15 | summary metric figures |
| h1 | 24px (1.5rem) | 1.2 | view title |
| h2 | 17px (1.0625rem) | 1.3 | section heading |
| body | 14px (0.875rem) | 1.55 | descriptions, forms, tables |
| small | 12px (0.75rem) | 1.45 | metadata, table headers, legends |

- Weights: 400 / 500 / 600 / 700 (never shift font-weight on hover/active) | Measure: 68ch max on descriptive copy | Tracking notes: `-0.015em` on Fraunces headings

## Color

- Strategy: Warm paper neutrals + deep spruce green (`H ~162`) dominant accent + warm burnt ochre (`H ~52`) secondary highlight for urgent priority and active execution. Completely outside the indigo/violet AI-slop band and avoiding default Tailwind slate.
- Distribution: 65 warm paper/charcoal canvas & surfaces / 25 ink typography & hairline rules / 10 spruce accent & semantic status signals
- Palette (Light default -> OKLCH | hex):
  - bg: oklch(0.975 0.006 85) | #f8f6f2
  - surface: oklch(0.996 0.002 85) | #fefdfb
  - surface-2: oklch(0.945 0.008 82) | #efece6
  - fg: oklch(0.215 0.016 55) | #1f1c18
  - muted: oklch(0.465 0.016 60) | #5e574e
  - border: oklch(0.878 0.010 80) | #dcd6cc
  - border-strong: oklch(0.755 0.014 78) | #b5ada1
  - accent: oklch(0.465 0.115 162) | #166a54
  - accent-fg: oklch(0.990 0.004 85) | #fcfbf9
  - success: oklch(0.470 0.120 152) | #187049
  - warning: oklch(0.555 0.140 52) | #b45a12
  - error: oklch(0.510 0.175 22) | #ba2d2d
  - info: oklch(0.485 0.115 235) | #1d6896
- Dark mode overrides (`[data-theme="dark"]`, Warm Ink Studio):
  - bg: oklch(0.168 0.010 60) | #141210
  - surface: oklch(0.212 0.012 60) | #1c1916
  - surface-2: oklch(0.265 0.013 60) | #27231f
  - fg: oklch(0.945 0.008 80) | #f0ece4
  - muted: oklch(0.705 0.014 72) | #a79f93
  - border: oklch(0.315 0.014 62) | #35302a
  - border-strong: oklch(0.415 0.016 65) | #4e473f
  - accent: oklch(0.695 0.125 162) | #39b391
  - accent-fg: oklch(0.185 0.035 162) | #09241c
  - success: oklch(0.720 0.130 152) | #44c082
  - warning: oklch(0.770 0.140 62) | #e5a145
  - error: oklch(0.700 0.155 22) | #e8726c
  - info: oklch(0.730 0.115 230) | #58a9dc

## Spacing, radius, shadow

- Spacing base: 4px, scale: `4, 8, 12, 16, 20, 24, 32` (`--space-1` through `--space-8`)
- Radius: 2 values max — `--radius: 6px` (panels, buttons, inputs, nodes) and `--radius-pill: 999px` (status pills, priority badges, live toggle)
- Shadow approach: Defined edge ONLY (`1px solid var(--color-border)`, `box-shadow: none` on panels and cards; floating toasts use a soft dark ambient shadow)

## Layout and composition

- Grid: 256px sidebar with grouped navigation + fluid workspace (`minmax(0, 1fr)`), full-width live guidance strip and 6-cell summary bar, asymmetric 8/4 dashboard deck below
- Spacing rhythm: tight within groups (`8px`–`12px`), generous between operational sections (`20px`–`24px`)
- Signature layout move: Live Next Step guidance bar + clickable 5-stage Job Lifecycle strip with directional flow arrows
- Density: balanced | Scanning: F-pattern (live state & next action top-left)
- Responsive: desktop-first workbench, cleanly stacking below `960px` with wrapping nav and >=36px–44px touch targets

## Components and states

- Button hierarchy: Primary solid (`--color-accent` fill, `--color-accent-fg` text, one per view), Secondary outlined (`--color-surface` + `--color-border-strong`), Tertiary quiet text (`Reset all`, `Clear fields`), Destructive outlined (`Simulate failure` inside active worker slot). Full state matrix: rest, hover, active (`translateY(1px)`), focus (`box-shadow` 2px ring + offset), disabled (`0.45` opacity), loading text
- Inputs: explicit visible `<label>` above every field, native types (`number`, `range`), live human priority label next to slider, inline validation preserving input
- Tables: left-aligned text/descriptions, right-aligned numeric columns, `font-variant-numeric: tabular-nums`, light horizontal dividers
- Status pills: sentence-case labels (`Waiting`, `Scheduled`, `Running`, `Completed`, `Failed`, `Idle`) with subtle color-independent indicator dots and clear contrast
- Empty states: friendly, instructive dashed wells telling the user exactly what to do next
- Focus ring: `box-shadow: 0 0 0 2px var(--color-bg), 0 0 0 4px var(--color-accent)` + `scroll-margin-top: 76px`

## Motion

- Duration scale: `--duration-instant: 100ms`, `--duration-fast: 160ms`, `--duration-normal: 220ms`
- Easing: `--ease-out: cubic-bezier(0.23, 1, 0.32, 1)`, `--ease-exit: cubic-bezier(0.4, 0, 1, 1)`
- What animates: `transform` and `opacity` only (plus crisp color hover states); theme switch suppresses transitions via `.theme-switching *`; `@media (prefers-reduced-motion: no-preference)` gates motion; zero decorative pulse

## Iconography

- Set: Custom unified rounded-stroke SVG icons | grid: `24x24` | stroke: `1.75px` | caps/joins: `round` / `round` (matching `6px` warm human geometry)

## Imagery and illustration

- Mode: Live data-structure visualizations only (SVG Max Heap binary tree, FIFO queue chain, separate-chaining hash bucket matrix, singly-linked-list history chain)

## Accessibility

- Contrast: WCAG 2.2 AA verified in both Light and Dark modes (>=4.5:1 body/meta, >=3:1 UI borders/icons)
- Focus: visible 2px `box-shadow` ring, `scroll-margin-top` clears sticky topbar
- Keyboard: full Tab/Enter/Space operability, clickable pipeline stages as `<button>` elements, `r` refresh shortcut, accessible theme toggle with `aria-pressed`
- Targets: `>= 36px` toolbar buttons, `>= 40px` nav & form controls
- Color independence: every status pill & heap root carries explicit human text; priority pills display numeric `P1`–`P10`

## Tokens (source of truth)

```css
:root {
  --font-display: "Fraunces", Georgia, serif;
  --font-body: "Plus Jakarta Sans", "Segoe UI", sans-serif;
  --font-mono: "JetBrains Mono", ui-monospace, monospace;
  --radius: 6px;
  --radius-pill: 999px;
  --color-bg: #f8f6f2;
  --color-bg: oklch(0.975 0.006 85);
  --color-surface: #fefdfb;
  --color-surface: oklch(0.996 0.002 85);
  --color-surface-2: #efece6;
  --color-surface-2: oklch(0.945 0.008 82);
  --color-fg: #1f1c18;
  --color-fg: oklch(0.215 0.016 55);
  --color-muted: #5e574e;
  --color-muted: oklch(0.465 0.016 60);
  --color-border: #dcd6cc;
  --color-border: oklch(0.878 0.010 80);
  --color-border-strong: #b5ada1;
  --color-border-strong: oklch(0.755 0.014 78);
  --color-accent: #166a54;
  --color-accent: oklch(0.465 0.115 162);
  --color-accent-fg: #fcfbf9;
  --color-accent-fg: oklch(0.990 0.004 85);
}
```

- Adapter: Plain CSS custom properties in `frontend/css/style.css`

## Cards and surfaces

- Panels: `1px solid var(--color-border)`, `box-shadow: none`, `border-radius: var(--radius)` (`6px`), `padding: 20px` | nesting: zero nested card-in-card boxes; inner lists and tables sit directly on the panel surface with hairline row dividers

## Slop audit

- Date: 2026-12-08 | Result: pass (0 tells remaining across `frontend-design-deslop` and `deslop-ui`)
- Notes: Verified live in headless Chrome at Desktop (`1440x950`) and Mobile (`390x844`) with `--demo` data. Confirmed Warm Editorial Workbench palette (paper & spruce green light default, warm charcoal dark sibling), Fraunces + Plus Jakarta Sans + JetBrains Mono typography, zero nested card-in-card boxes, zero single-side accent bars, zero em dashes, zero generic dark-SaaS tells, single-row desktop topbar, and plain-English live guidance.

## Changelog

- 2026-12-08: Initial `DESIGN.md` created (Industrial Dispatch dark theme).
- 2026-12-08: Redesigned to Warm Editorial Workbench (paper-and-ink light default + warm charcoal dark sibling, `Fraunces` + `Plus Jakarta Sans` + `JetBrains Mono`, spruce green accent, eliminated Tailwind slate palette, nested containers, single-side nav accent bar, and cryptic jargon in favor of plain-English guidance and descriptive views).
