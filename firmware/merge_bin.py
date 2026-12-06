# PlatformIO post-build steps:
# - write .pio/build/<env>/firmware-merged.bin, a single image that esptool or a browser flasher
#   (ESP Web Tools, esptool-js) can write at offset 0x0;
# - publish firmware.bin and manifest.json into ../worker/public/firmware/, so the next
#   `npx wrangler deploy` serves them and every Stick updates itself over the air.
import hashlib
import json
import os
import re
import shutil

Import("env")


def merge_bin(source, target, env):
    out = env.subst("$BUILD_DIR/firmware-merged.bin")
    images = []
    for offset, path in env.get("FLASH_EXTRA_IMAGES", []):
        images += [offset, f'"{env.subst(path)}"']
    images += [env.subst("$ESP32_APP_OFFSET"), f'"{target[0].get_abspath()}"']
    env.Execute(
        f'"$PYTHONEXE" "$UPLOADER" --chip esp32s3 merge_bin -o "{out}" '
        "--flash_mode keep --flash_freq keep --flash_size keep " + " ".join(images)
    )


def publish(source, target, env):
    project = env.subst("$PROJECT_DIR")
    dest = os.path.join(project, "..", "worker", "public", "firmware")
    if not os.path.isdir(os.path.join(project, "..", "worker")):
        return
    with open(os.path.join(project, "src", "version.h")) as f:
        version = int(re.search(r"#define FW_VERSION (\d+)", f.read()).group(1))
    binary = target[0].get_abspath()
    with open(binary, "rb") as f:
        data = f.read()
    os.makedirs(dest, exist_ok=True)
    shutil.copyfile(binary, os.path.join(dest, "StickS3-Commute.bin"))
    manifest = {
        "version": version,
        "url": "/firmware/StickS3-Commute.bin",
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
    }
    with open(os.path.join(dest, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2)
    print(f"Published firmware v{version} to worker/public/firmware (deploy the Worker to release it)")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)
env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", publish)
