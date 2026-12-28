# Copyright (C) 2021 The LineageOS Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Needed by the Pixel C
function fetch_smaug_nvram() {
  echo -n "Fetching Smaug nvram from Android Dumps...";

  mkdir -p ${LINEAGE_ROOT}/${OUTDIR}/foster/external/bcm/bcm4354
  wget -q 'https://dumps.tadiphone.dev/dumps/google/dragon/-/raw/ryu-user-8.1.0-OPM8.190605.005-5749003-release-keys/system/etc/wifi/bcmdhd.cal' -O $(realpath ${LINEAGE_ROOT}/${OUTDIR}/foster/external/bcm/bcm4354/bcmdhd.cal)

  echo "";
}

# Needed by the Pixel C (tegra-x1-lineage): its board firmware, unchanged, as
# Google's ryu OPM8.190605.005 image has it (sha256 checked)
function fetch_smaug_firmware() {
  echo -n "Fetching Smaug firmware from Android Dumps...";

  local base='https://dumps.tadiphone.dev/dumps/google/dragon/-/raw/ryu-user-8.1.0-OPM8.190605.005-5749003-release-keys'
  local dir=${LINEAGE_ROOT}/${OUTDIR}/foster/external/dragon
  mkdir -p ${dir}
  local f sum
  while read -r f sum; do
    wget -q "${base}/${f}" -O "${dir}/${f##*/}.tmp" &&
      echo "${sum}  ${dir}/${f##*/}.tmp" | sha256sum -c --status &&
      mv "${dir}/${f##*/}.tmp" "${dir}/${f##*/}" ||
      { rm -f "${dir}/${f##*/}.tmp"; echo -n " ${f##*/} failed"; }
  done <<'EOF'
system/etc/wifi/bcmdhd.cal 773338d731e14527d65638da8a5cd912ee499cdf45ea7a1aa2972e47c07bcae3
vendor/firmware/fw_bcmdhd.bin bec227ef528812bbc9c55c4ccb3589535fe9e87601e9d29be0bcb89ef17cdfee
vendor/firmware/bcm4350c0.hcd 76c86a2f5d935d25287bc586643c4ead5f549b565bc023be1306299712b7bb34
vendor/firmware/rt5677_elf_vad 393b3bfd6ce6399ec0fc3e67c1930890a654e9ed9a15048040933b646a0f0306
EOF

  echo "";
}

# The previous default crashes the current firmware
function patch_nvrams() {
  echo -n "Patching nvram default ccodes...";

  sed -i 's/ccode=XR/ccode=XY/' ${LINEAGE_ROOT}/${OUTDIR}/foster/rel-30/bcm/bcm4354/nvram_jetsonE_cv_4354.txt
  sed -i 's/ccode=0/ccode=XY/'  ${LINEAGE_ROOT}/${OUTDIR}/foster/external/bcm/bcm4354/bcmdhd.cal

  echo "";
}

function patch_nvblob() {
  echo -n "Patching nvblob_v2 output path...";

  sed -i "s/e\['outfile'\]/os.path.join\(out_path,e\['outfile'\]\)/" ${LINEAGE_ROOT}/${OUTDIR}/foster/rel-30/bootloader/nvblob_v2

  echo "";
  echo -n "Patching nvblob_v2 to support python3...";

  patch --no-backup-if-mismatch -d ${LINEAGE_ROOT}/${OUTDIR} -p1 1>/dev/null 2>&1 < ${LINEAGE_ROOT}/device/nvidia/foster/extract/nvblob-py3.patch

  echo "";
}

function patch_jetson_dtb() {
  echo -n "Patching jetson tx1 bootloader dtb...";

  fdtput -r ${LINEAGE_ROOT}/${OUTDIR}/foster/r32/bootloader/jetson_cv/tegra210-jetson-tx1-p2597-2180-a01-devkit.dtb /chosen/verified-boot

  echo "";
}

function patch_tnspec() {
  echo -n "Patching tnspec octal conversion...";

  sed -i 's/"0000/"0/' ${LINEAGE_ROOT}/${OUTDIR}/foster/rel-30/tnspec/foster.json
  sed -i 's/"00/"0o/' ${LINEAGE_ROOT}/${OUTDIR}/foster/rel-30/tnspec/foster.json

  echo "";
}

fetch_smaug_nvram;
fetch_smaug_firmware;
patch_nvrams;
patch_nvblob;
patch_jetson_dtb;
patch_tnspec;
