#!/usr/bin/env bash
set -ex
script_path="$(readlink -f "${BASH_SOURCE:-$0}")"
script_dir="$(dirname "$script_path")"
# One package set per Debian release: the Debian 12 packages also install on Ubuntu 24.04
for version in 12 13; do
  docker buildx build -t "debbuild:debian${version}" --build-arg DEBIAN_VERSION="${version}" \
    -f "${script_dir}/deb.Dockerfile" --progress=plain "${script_dir}/../../../.."
  docker run --rm -v ".:/host" --entrypoint bash "debbuild:debian${version}" -c "cp ./*.deb /host/"
done
