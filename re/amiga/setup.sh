#!/bin/sh
# Rebuilds, in a work directory, everything needed to read the Amiga games from their IPF
# images. Nothing it makes is kept in the repo (the game's files stay on the machine).
#   re/amiga/setup.sh <work dir> <dir with the IPF files>
# Needs: git, gcc, make, g++, python3, curl, unzip, java 21. Written 2026-12-18.
set -e
W=$(realpath "$1"); IPF=$(realpath "$2"); HERE=$(dirname "$(realpath "$0")")
mkdir -p "$W"; cd "$W"

# 1. capsimg: the library that reads IPF (open build of SPS's).
[ -d capsimg ] || git clone -q --depth 1 https://github.com/FrodeSolheim/capsimg.git
[ -f lib/libcapsimage.so ] || { (cd capsimg && ./bootstrap && ./configure && make -j8)
  mkdir -p lib && cp capsimg/CAPSImg/libcapsimage.so.5.1 lib/ && ln -sf libcapsimage.so.5.1 lib/libcapsimage.so; }

# 2. disk-analyse: IPF -> ADF. "caps=y" is essential: without it IPF files are not probed.
[ -d du ] || git clone -q --depth 1 https://github.com/keirf/disk-utilities.git du
[ -x du/disk-analyse/disk-analyse ] || make -C du -j8 caps=y
export LD_LIBRARY_PATH="$W/lib:$W/du/libdisk"
mkdir -p adf
D=du/disk-analyse
for f in "$IPF"/Pinball*Dreams*Disk*.ipf; do n=$(echo "$f" | sed 's/.*Disk \([0-9]\).*/pd\1/')
  $D/disk-analyse -c $D/formats -f "Pinball Dreams" "$f" adf/$n.adf; done
for f in "$IPF"/Pinball*Fantasies*AGA*Disk*.ipf; do n=$(echo "$f" | sed 's/.*Disk \([0-9]\).*/pfa\1/')
  $D/disk-analyse -c $D/formats -f "Pinball Fantasies AGA" "$f" adf/$n.adf; done

# 3. amitools (xdftool) and capstone, then the files off the Fantasies disks.
[ -d venv ] || { python3 -m venv venv; venv/bin/pip install -q amitools capstone; }
mkdir -p x; for i in 1 2 3 4; do venv/bin/xdftool adf/pfa$i.adf unpack x/pfa$i >/dev/null; done

# 4. Ghidra 12.0.1 with BartmanAbyss's Amiga extension (the extension must match the version).
if [ ! -d ghidra ]; then
  curl -sL -o g.zip https://github.com/NationalSecurityAgency/ghidra/releases/download/Ghidra_12.0.1_build/ghidra_12.0.1_PUBLIC_20260114.zip
  curl -sL -o e.zip https://github.com/BartmanAbyss/ghidra-amiga/releases/download/20260128/ghidra_12.0.1_PUBLIC_20260128_ghidra-amiga.zip
  unzip -q g.zip && mv ghidra_12.0.1_PUBLIC ghidra && unzip -q e.zip -d ghidra/Ghidra/Extensions/
fi

# 5. Import and decompile each table: pa.c (Party Land), pb.c, pc.c, pd.c, with .funcs lists.
mkdir -p proj
for t in pfa2/pinfilea:pa pfa1/pinfileb:pb pfa3/pinfilec:pc pfa4/pinfiled:pd; do
  f=${t%%:*}; o=${t##*:}; b=$(basename $f)
  ghidra/support/analyzeHeadless proj amiga -import x/$f.dat -overwrite >/dev/null 2>&1
  ghidra/support/analyzeHeadless proj amiga -process $b.dat -noanalysis -scriptPath "$HERE" \
    -postScript ExportC.java "$W/$o.c" >/dev/null 2>&1
done
echo "done: $W/x (files), $W/p?.c (decompiled), $W/amiga.gpr (Ghidra project in $W/proj)"
