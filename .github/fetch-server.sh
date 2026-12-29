#!/bin/sh
# Puts the `microrti` server of a release of MicroRTI, for the network tests, in .rti/ (MICRORTI_BIN names it):
#   MICRORTI_REF=<tag> .github/fetch-server.sh <archive of that release> <its SHA-256>
# from the root of the repository.
set -eu
archive=$1
sum=$2
mkdir -p .rti
cd .rti
curl --proto '=https' --tlsv1.2 --silent --show-error --fail --location --remote-name \
  "https://github.com/microrti/microrti/releases/download/$MICRORTI_REF/$archive"
# Compared here: what --check does of a sum it cannot read depends on the system.
if command -v sha256sum > /dev/null; then
  found=$(sha256sum < "$archive")
else
  found=$(shasum --algorithm 256 < "$archive")
fi
if [ "${found%% *}" != "$sum" ]; then
  echo "$archive has the SHA-256 ${found%% *}, not $sum"
  exit 1
fi
case "$archive" in
  # The bash of the Windows runners has no unzip; Windows PowerShell is always there.
  *.zip)
    powershell -NoProfile -Command "Expand-Archive -LiteralPath '$archive' -DestinationPath unpacked"
    mv unpacked/microrti.exe . ;;
  *) tar -xzf "$archive" --strip-components 1 "${archive%.tar.gz}/microrti" ;;
esac
./microrti --version
