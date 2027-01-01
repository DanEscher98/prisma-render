@AGENTS.md

## This is our fork

- `origin` is our fork (`DanEscher98/prisma-render`): work here, on short branches from `dev`, and push only here, when asked. This wins over the repository named in AGENTS.md.
- `upstream` is the original (`Mdx2025/prisma-render`): only to fetch their additions and fixes. Pushing to it is switched off.
- To catch up: `git fetch upstream dev`, look at `dev..upstream/dev`, and merge on a `sync/...` branch in its own worktree. See "Merging their work".
- Scene tools and previews stay in `~/workspace/DColinGrimoire`, mostly `.claude/skills/prisma-render/kit/`. Only the engine lives here.
- Some of those tools use this folder's `./prisma` for whole square pictures. After a change of branch run `make filter8` (upstream's faster denoiser, same pictures), without the 9:16 crop, so that the code and the program match.

## First task of the day: upstream first

Before the first task of each day, catch up with upstream, so that we do not drift apart. A question that changes nothing can be answered at once.

1. Done today already? `grep -h "^# $(date +%F)T.* upstream" ~/workspace/prisma-render/devlog/*.md`. If there is an entry, go on with the task. If there is a `sync/` branch of today without an entry, the merge is still under way: finish it, or ask the session that has it.
2. Save what the user asked for as a plan, before anything else: `~/workspace/prisma-render/.claude/plans/$(date +%F)-topic.md`, with their own words, the goal, the steps and how to check it. Tell the user that it is saved and that upstream comes first.
3. Reconcile as in "Merging their work". If there is nothing new, write an entry of one line and go on.
4. When `dev` is in order with upstream (merged, or refused with the reason in the log), read the plan again, correct what the merge changed, and implement it in its own worktree from the new `dev`.

## Merging their work

- Where both sides solved the same thing, compare the two and choose. Theirs is not better for being newer, nor ours for being ours. Taking a part, or leaving it out, is fine.
- Run every suite. If in doubt, tests are not enough: draw the same scenes with both (`kit/preview.py`, `options.py`, stills of our real scenes) and look at them, and measure time and memory with `benchmarks/` and our scenes.
- Our pictures must not change without a reason that is written down: compare a CPU frame byte for byte, and GPU with CPU.
- Write a log entry for every merge and every approach that we take, change or refuse.

## Logs (`devlog/`, not in git)

- One file for two weeks, named after its first day: `~/workspace/prisma-render/devlog/2027-01-01.md`. Always in the main checkout, also when the work is in a worktree. Add to the end of the newest file. If that one began 14 or more days ago, start a new file with the date of today.
- One entry for each decision or experiment: `# 2027-01-01T1204 upstream: what it is about` (time from `date +%Y-%m-%dT%H%M`; the daily catch-up always starts with `upstream`). Under it, always with these names: `## Context`, `## Options`, `## Evidence` (commands, numbers, paths of pictures), `## Decision: topic`, `## Why: topic`, `## Revisit: topic`. The topic in the title shows what an answer belongs to. Give the commits of both sides.
- Never change an old entry: write a new one that names it. Look here before taking up something from upstream that we may have refused before.
- Read them with `mdq` (jq for Markdown, in `~/.local/bin`), not whole: `grep -h '^# ' devlog/*.md` lists the entries, `mdq '# Decision' FILE` shows every decision, `mdq '# denoiser | # Why' FILE` one part of one entry, `mdq '# denoiser | :-: * :-: *' FILE` its tables.

## Tests and previews run on this machine

- While testing a scene, always render previews and option sheets here, so iterations stay quick and cheap. This is the default (`options.py` without `--on`).
- Exception: what only the GPU can draw, such as smoke lit by lamps (`SMK2`) or light and materials in curved space (`"space"`). Then rent it, with small sizes and few frames.
- For architecture, geometry, route, timing and how light bends in curved space, start with `kit/preview.py` (in DColinGrimoire): bare shapes and a map, no textures, no render. `--space` tries other curvatures, and the map shows the ways of the light.
- Textures and light are another question: a few stills of the section in doubt (`options.py`).
- The rented GPU is for the full render of a settled scene: `kit/render.sh --gpu`.
