---
name: verify
description: Check Prisma's CPU renderer and Berry POP example without a web service.
---

# Verify Prisma

Run from the repository root. On the MDX fleet, run commands through test-remote.

1. Run `make check` for the C++ core. Expect a PASS covering traversal, normals, PPM and thread determinism.
2. For scene changes, run `pnpm --dir examples/berry-pop install --frozen-lockfile --ignore-scripts`, then `make check-demo`.
3. Verify both 640×640 PNGs in `out`: F000 raspberry (401256 triangles), F001 strawberry (324644 triangles). Check framing, leaf orientation, highlights and absence of missing geometry against the references in the example.
4. Report the commands and any skipped checks. These are offline files, not a deployment.
