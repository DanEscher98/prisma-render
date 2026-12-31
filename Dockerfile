# The tools to build, test and render with Prisma, the same on every machine.
# The source is mounted, not copied, so edits need no new image:
#   docker build -t prisma .
#   docker run --rm --user $(id -u):$(id -g) -v "$PWD:/prisma" -v prisma-ccache:/ccache prisma make -j4 check-studio
# g++ 11 gives the same picture bytes as our Ubuntu 22.04 machine. The engine is built
# inside for the CPU it runs on: keep that folder's build/ apart from the host's.
FROM python:3.11-slim-bookworm
RUN apt-get update && apt-get install -y --no-install-recommends g++-11 make ccache \
 && rm -rf /var/lib/apt/lists/* \
 && ln -s /usr/bin/g++-11 /usr/local/bin/g++ && ln -s /usr/bin/g++-11 /usr/local/bin/c++ \
 && mkdir -m 777 /ccache
COPY studio/requirements-csg.txt /tmp/
RUN pip install --no-cache-dir -r /tmp/requirements-csg.txt
ENV CCACHE_DIR=/ccache CCACHE_MAXSIZE=5G PYTHONDONTWRITEBYTECODE=1 HOME=/tmp
WORKDIR /prisma
