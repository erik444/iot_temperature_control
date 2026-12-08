# Remove httptools from uvicorn (Phase 5, 2026-12-07).
#
# httptools 0.7.1 does not compile for Pi2 with GCC 15: the NEON code of its
# bundled llhttp parser mixes vector types (uint8x16_t and uint16x8_t), and
# GCC 15 makes that an error. httptools is only a faster HTTP parser.
# Without it, uvicorn uses h11 (pure Python), which is enough for the dashboard.
RDEPENDS:${PN}:remove = "python3-httptools"
