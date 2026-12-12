# SPDX-License-Identifier: MIT
# Pixel C (dragon) firmware that linux-firmware doesn't have: the board's own Wi-Fi
# firmware and NVRAM, the Bluetooth patch and the RT5677 hotword DSP image. They come
# from the user's own stock Pixel C (never from git): lineage/apply.sh copies them
# into DRAGON_FW_DIR. Board-specific names (google,smaug-rev8, the first compatible of
# the Pixel C device tree) are tried first by brcmfmac and btbcm, so the Shield's
# generic brcmfmac4354-sdio.bin / BCM4354.hcd stay untouched in the unified build.
# The deep sleep entry code for the BPMP (tegra_sc7_entry.fw) is this project's own
# open code (firmware/tegra210-sc7entry), built by lineage/apply.sh. The warm-boot
# image the boot ROM runs on wake-up from SC7 (tegra_lp0_resume.fw) is Google's signed
# one from the stock factory image (firmware/tegra210-lp0/extract-stock.py); without
# it the kernel only switches the CPU rail off.
# GPU (GM20B), XUSB, NVDEC/NVENC/NVJPG/VIC come from linux-firmware
# (linux_firmware_nvidia-tegra210, already in the product).
# From the tegra-x1-lineage project (lineage/device-foster).

DRAGON_FW_DIR   := vendor/tegra-x1-lineage/dragon-firmware
DRAGON_FW_BOARD := google,smaug-rev8

# source in DRAGON_FW_DIR : destination under /vendor/firmware; each one optional.
# Sources (Google's last Pixel C image, ryu OPM8.190605.005, unless noted; apply.sh
# checks each against its sha256):
#   brcmfmac4354-sdio.bin   stock fw_bcmdhd.bin (BCM4354 7.35.107.1), or with
#                           DRAGON_WIFI_FW=sae this project's patched WPA3 build of it
#   brcmfmac4354-sdio.txt   stock system/etc/wifi/bcmdhd.cal (Wi-Fi NVRAM/calibration,
#                           the file LineageOS's foster extraction fetches too)
#   BCM4354.hcd             stock bcm4350c0.hcd (Bluetooth patch)
#   rt5677_elf_vad          stock rt5677_elf_vad (RT5677 hotword DSP)
#   tegra_sc7_entry.fw      built from firmware/tegra210-sc7entry (open source)
#   tegra_lp0_resume.fw     carved from the image's bootloader by
#                           firmware/tegra210-lp0/extract-stock.py (signed by Google)
DRAGON_FW_FILES := \
    brcmfmac4354-sdio.bin:brcm/brcmfmac4354-sdio.$(DRAGON_FW_BOARD).bin \
    brcmfmac4354-sdio.txt:brcm/brcmfmac4354-sdio.$(DRAGON_FW_BOARD).txt \
    BCM4354.hcd:brcm/BCM4354.$(DRAGON_FW_BOARD).hcd \
    rt5677_elf_vad:rt5677_elf_vad \
    tegra_sc7_entry.fw:nvidia/tegra210/tegra_sc7_entry.fw \
    tegra_lp0_resume.fw:nvidia/tegra210/tegra_lp0_resume.fw

# The tablet product installs the Wi-Fi firmware through the dragon_bcm4354 module
# instead (it replaces the Cypress package and its CLM blob, see full_foster_tab.mk):
# one install rule per path
ifneq ($(filter %_tab,$(TARGET_PRODUCT)),)
ifneq ($(wildcard $(DRAGON_FW_DIR)/Android.bp),)
DRAGON_FW_FILES := $(filter-out brcmfmac4354-sdio.bin:%,$(DRAGON_FW_FILES))
endif
# lineage/apply.sh writes config.mk (the USB dongle firmware choice).
# Tegra210 firmware: linux-firmware's own linux_firmware_nvidia-tegra210 package (added by
# NVIDIA's t210.mk) installs as is: nvdec, nvenc, nvjpg, vic04, xusb + gm20b is exactly the
# set the build needs (owner 12-04: only the firmware the build needs; owner 12-07: activate
# all hardware, so NVJPG is in). No dragon copy of it: Soong writes an install rule for every
# module, so a second module on the same paths fails the build even with overrides
# (build 22 gate, 2026-12-08), and NVIDIA's shared t210-common stays unforked.
-include $(DRAGON_FW_DIR)/config.mk
endif

PRODUCT_COPY_FILES += \
    $(foreach f,$(DRAGON_FW_FILES), \
        $(if $(wildcard $(DRAGON_FW_DIR)/$(call word-colon,1,$(f))), \
            $(DRAGON_FW_DIR)/$(call word-colon,1,$(f)):$(TARGET_COPY_OUT_VENDOR)/firmware/$(call word-colon,2,$(f))))
