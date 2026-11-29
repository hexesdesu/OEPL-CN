# Patch TFT_eSPI 2.5.43 with an ESP32-C5 processor port.
#
# Upstream 2.5.43 predates the C5 and falls through to the original ESP32
# processor code, which references VSPI_HOST / SPI_MOSI_DLEN_REG and does not
# compile on C5.  The port files are adapted from RockBase's C5 work as packed
# by the SquachWatch-CYD project:
#   https://github.com/skizzophrenic/SquachWatch-CYD/tree/master/boards/nm-cyd-c5-tft_espi
#
# This script is intentionally a no-op for every environment except the
# ESP32-C5 family: BLE_ONLY_C5* and the short-named C5R8_32M (the short name
# avoids Windows MAX_PATH overflow in SCons response files).  It is idempotent:
# it may run on every build.

Import("env")

import os
import shutil


def patch_tft_espi_for_c5():
    if not (env["PIOENV"].startswith("BLE_ONLY_C5") or env["PIOENV"] == "C5R8_32M"):
        return

    # SCons writes every long compiler command to a temporary file and deletes
    # it via atexit.  Under WorkBuddy each deletion goes through the bulk-delete
    # guard and can stall the build.  Leave those small response files in the
    # build directory instead; no file is deleted, and the guard is untouched.
    import SCons.Platform

    if not getattr(SCons.Platform, "_oepl_tmpfile_cleanup_patched", False):
        original_register = SCons.Platform.atexit.register

        def register_without_tmpfile_cleanup(func, *args, **kwargs):
            if getattr(func, "__name__", "") == "tmpfile_cleanup":
                return None
            return original_register(func, *args, **kwargs)

        SCons.Platform.atexit.register = register_without_tmpfile_cleanup
        SCons.Platform._oepl_tmpfile_cleanup_patched = True

    project_dir = env.subst("$PROJECT_DIR")
    libdeps_dir = env.subst("$PROJECT_LIBDEPS_DIR")
    env_name = env["PIOENV"]

    src_dir = os.path.join(project_dir, "scripts", "tft_espi_c5")
    lib_dir = os.path.join(libdeps_dir, env_name, "TFT_eSPI")

    if not os.path.isdir(lib_dir):
        raise RuntimeError(
            "TFT_eSPI is not installed at %s yet; cannot apply the ESP32-C5 patch. "
            "This script must run after the library manager." % lib_dir
        )

    processor_dir = os.path.join(lib_dir, "Processors")
    for name in ("TFT_eSPI_ESP32_C5.c", "TFT_eSPI_ESP32_C5.h"):
        source = os.path.join(src_dir, name)
        target = os.path.join(processor_dir, name)
        if not os.path.isfile(source):
            raise RuntimeError("Missing ESP32-C5 TFT_eSPI source: %s" % source)
        shutil.copyfile(source, target)

    edits = (
        (
            "TFT_eSPI.h",
            '  #include "Processors/TFT_eSPI_ESP32_C3.h"\n',
            '  #include "Processors/TFT_eSPI_ESP32_C3.h"\n'
            '#elif defined(CONFIG_IDF_TARGET_ESP32C5)\n'
            '  #include "Processors/TFT_eSPI_ESP32_C5.h"\n',
        ),
        (
            "TFT_eSPI.cpp",
            "    #include \"Processors/TFT_eSPI_ESP32_C3.c\" // Tested with SPI (8-bit parallel will probably work too!)\n",
            "    #include \"Processors/TFT_eSPI_ESP32_C3.c\" // Tested with SPI (8-bit parallel will probably work too!)\n"
            "  #elif defined(CONFIG_IDF_TARGET_ESP32C5)\n"
            "    #include \"Processors/TFT_eSPI_ESP32_C5.c\"\n",
        ),
    )

    for filename, anchor, replacement in edits:
        path = os.path.join(lib_dir, filename)
        with open(path, "r", encoding="utf-8", errors="surrogateescape") as handle:
            text = handle.read()
        if "TFT_eSPI_ESP32_C5" in text:
            continue
        count = text.count(anchor)
        if count != 1:
            raise RuntimeError(
                "%s: expected exactly one ESP32-C3 include anchor, found %d. "
                "TFT_eSPI has changed shape; re-check the C5 patch." % (path, count)
            )
        text = text.replace(anchor, replacement)
        with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
            handle.write(text)
        print("TFT_eSPI: added ESP32-C5 branch to %s" % filename)

    # TFT_eSPI gates every PSRAM allocation (sprites -> UI drawing and image
    # conversion framebuffers, plus smooth-font glyph metrics) behind:
    #     #if defined (ESP32) && defined (CONFIG_SPIRAM_SUPPORT)
    # Both macros come from Arduino 2.x / IDF 4.x. Arduino 3.x (IDF 5.x) uses
    # CONFIG_SPIRAM instead and C5 has neither the bare "ESP32" macro nor
    # CONFIG_SPIRAM_SUPPORT, so sprites silently fell back to internal RAM.
    # Widen the guard to also accept the C5 so ps_calloc()/ps_malloc() are
    # actually used. psramFound() is still required at runtime, so this is
    # harmless on a C5 without PSRAM.
    psram_files = (
        "TFT_eSPI.cpp",
        os.path.join("Extensions", "Sprite.cpp"),
        os.path.join("Extensions", "Smooth_font.cpp"),
    )
    old_guard = "#if defined (ESP32) && defined (CONFIG_SPIRAM_SUPPORT)"
    new_guard = "#if (defined (ESP32) && defined (CONFIG_SPIRAM_SUPPORT)) || defined (CONFIG_IDF_TARGET_ESP32C5)"
    marker = "CONFIG_IDF_TARGET_ESP32C5) /* OEPL-PSRAM */"
    new_guard_marked = (
        "#if (defined (ESP32) && defined (CONFIG_SPIRAM_SUPPORT)) "
        "|| defined (CONFIG_IDF_TARGET_ESP32C5) /* OEPL-PSRAM */"
    )
    for rel in psram_files:
        path = os.path.join(lib_dir, rel)
        with open(path, "r", encoding="utf-8", errors="surrogateescape") as handle:
            text = handle.read()
        if marker in text:  # already patched on a previous build
            continue
        count = text.count(old_guard)
        if count == 0:
            print("TFT_eSPI: no PSRAM guard in %s (upstream changed); skipped" % rel)
            continue
        text = text.replace(old_guard, new_guard_marked)
        with open(path, "w", encoding="utf-8", errors="surrogateescape") as handle:
            handle.write(text)
        print("TFT_eSPI: enabled PSRAM for C5 in %d guard(s) in %s" % (count, rel))

    # The Waveshare ESP32-C5-LCD-2.73 panel is 320x320, but TFT_eSPI's
    # ILI9488_Defines.h hardcodes 320x480. Patch it for the LCD env only.
    if env_name == "BLE_ONLY_C5LCD_N32R8":
        defines = os.path.join(lib_dir, "TFT_Drivers", "ILI9488_Defines.h")
        with open(defines, "r", encoding="utf-8", errors="surrogateescape") as handle:
            text = handle.read()
        if "OEPL-C5LCD" not in text:
            old = "#define TFT_HEIGHT 480"
            if text.count(old) != 1:
                raise RuntimeError("ILI9488_Defines.h: expected one TFT_HEIGHT 480, found %d" % text.count(old))
            text = text.replace(old, "#define TFT_HEIGHT 320 /* OEPL-C5LCD: 2.73in panel */")
            with open(defines, "w", encoding="utf-8", errors="surrogateescape") as handle:
                handle.write(text)
            print("TFT_eSPI: ILI9488 height set to 320 for the 2.73in panel")


patch_tft_espi_for_c5()
