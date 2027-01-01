TOOLCHAIN := /tmp/llvm-mingw-toolchain.cmake
BUILD_DIR := build-mingw
SDL2_DIR  := /tmp/SDL2-2.32.10/x86_64-w64-mingw32
DEPLOY_TO ?= /mnt/c/halogen-run
LLVM_MINGW := /tmp/llvm-mingw-20250910-ucrt-ubuntu-22.04-x86_64

WINHOST_BUILD := build-win
DESKTOP_BUILD ?= build-desktop
WINHOST_LLVM_BUILD := build-winhost-llvm
WINHOST_DEPLOY ?= /mnt/c/halogen-winhost
RECOMP_DIR ?= $(HOME)/git/halogen/output/champions-of-norrath-stable
# [tmp] item 39e: lld --symbol-ordering-file for the llvm-mingw Windows host build;
# empty = off. make winhost-llvm-configure HALOGEN_SYMBOL_ORDERING=/abs/path.txt && make winhost-llvm-build
HALOGEN_SYMBOL_ORDERING ?=

.PHONY: desktop-configure desktop-build winhost-mod-configure winhost-mod-build recomp-win recomp-linux release-windows release-linux release-macos gpudraw-shaders winhost-configure winhost-build winhost-deploy winhost-llvm-configure winhost-llvm-build winhost-pgo-gen winhost-pgo-train winhost-pgo winhost-pgo-all win-configure win-build win-package win-deploy win-run win-all clean-win render boot-check

LABEL ?= run
SECONDS ?= 25
EXTRA ?=

render:
	$(MAKE) -C build-render -j8 halogen-render 2>&1 | tail -30

boot-check:
	tools/boot_check.sh $(LABEL) --seconds $(SECONDS) --extra "$(EXTRA)"

win-configure:
	cmake -B $(BUILD_DIR) -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE=$(TOOLCHAIN) \
		-DCMAKE_BUILD_TYPE=Release \
		-DSDL2_DIR=$(SDL2_DIR)/lib/cmake/SDL2 \
		-DCMAKE_PREFIX_PATH=$(SDL2_DIR) \
		-DSDL2_NO_MWINDOWS=1

win-build:
	cmake --build $(BUILD_DIR) -j8 --target halogen-gui

win-package:
	@mkdir -p $(BUILD_DIR)/dist
	cp $(BUILD_DIR)/halogen-gui.exe $(BUILD_DIR)/dist/
	cp $(LLVM_MINGW)/x86_64-w64-mingw32/bin/libc++.dll $(BUILD_DIR)/dist/
	cp $(LLVM_MINGW)/x86_64-w64-mingw32/bin/libunwind.dll $(BUILD_DIR)/dist/
	cp $(SDL2_DIR)/bin/SDL2.dll $(BUILD_DIR)/dist/
	cp $(BUILD_DIR)/ThirdParty/ffmpeg-prefix/src/ffmpeg_external/bin/*.dll $(BUILD_DIR)/dist/
	@echo "packaged: $$(ls $(BUILD_DIR)/dist/ | wc -l) files, $$(du -sh $(BUILD_DIR)/dist/ | cut -f1)"

win-deploy: win-package
	@mkdir -p $(DEPLOY_TO)
	rsync -a --delete $(BUILD_DIR)/dist/ $(DEPLOY_TO)/
	@[ -f bin/SLUS_205.65 ] && rsync -a bin/SLUS_205.65 $(DEPLOY_TO)/bin/ && mkdir -p $(DEPLOY_TO)/bin || true
	@echo "deployed to $(DEPLOY_TO) — run: $(DEPLOY_TO)\\halogen-gui.exe"

CD_ROOT ?= C:\halogen-run\bin\disc
ELF     ?= C:\halogen-run\bin\SLUS_205.65
TIMEOUT ?= 30

win-run:
	/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe -NoProfile -Command "\$$env:GRANITE_VULKAN_PRESENT_WAIT_LATENCY=0; \$$env:GRANITE_VULKAN_NO_VALIDATION=1; \$$exe='C:\halogen-run\halogen-gui.exe'; \$$p=Start-Process \$$exe -ArgumentList @('--cd-root','$(CD_ROOT)','$(ELF)') -WorkingDirectory (Split-Path \$$exe) -RedirectStandardOutput C:\halogen-run\stdout.log -RedirectStandardError C:\halogen-run\stderr.log -PassThru; Start-Sleep -Seconds $(TIMEOUT); if(!\$$p.HasExited){Stop-Process -Id \$$p.Id -Force}; Write-Host '---stderr---'; Get-Content C:\halogen-run\stderr.log | Select-Object -Last 40"

win-all: win-configure win-build win-deploy

clean-win:
	rm -rf $(BUILD_DIR)

# Windows host (item 18): Ubuntu mingw-w64 GCC cross build, deployed to C:\halogen-winhost.
winhost-configure:
	cmake -S . -B $(WINHOST_BUILD) -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/hosts/desktop/mingw-w64-gcc.cmake \
		-DCMAKE_BUILD_TYPE=Release -DSDL2_DIR=/mnt/c/SDL2-2.32.10/cmake \
		-DRECOMP_DIR=$(RECOMP_DIR) -DGRANITE_VULKAN_DXGI_INTEROP=OFF \
		-DPS2X_ENABLE_FFMPEG=OFF -DPS2X_ENABLE_DEBUG_UI=OFF -DPS2X_ENABLE_LTO=OFF \
		-DPS2X_ENABLE_SCCACHE=OFF -DPS2X_ENABLE_AGRESSIVE_LOGS=OFF \
		-DFETCHCONTENT_SOURCE_DIR_RAYLIB=$(HOME)/git/halogen/build-render/_deps/raylib-src \
		-DFETCHCONTENT_FULLY_DISCONNECTED=ON $(WINHOST_CMAKE_EXTRA)

# HALOGEN_GPU_DRAW shaders: GLSL to an embedded SPIR-V header (glslangValidator).
gpudraw-shaders:
	tools/gpudraw_shaders.sh
	tools/gpudraw_tex_shaders.sh
	tools/gpudraw_fx_shaders.sh

winhost-build:
	ninja -C $(WINHOST_BUILD) -j16 halogen-windows-host

# Desktop host (item 39i): the same sources natively on Linux/macOS (target
# halogen-desktop; Windows keeps the halogen-windows-host name above).
desktop-configure:
	cmake -S . -B $(DESKTOP_BUILD) -G Ninja \
		-DCMAKE_BUILD_TYPE=Release \
		-DRECOMP_DIR=$(RECOMP_DIR) \
		-DPS2X_ENABLE_FFMPEG=OFF -DPS2X_ENABLE_DEBUG_UI=OFF -DPS2X_ENABLE_LTO=OFF \
		-DPS2X_ENABLE_SCCACHE=OFF -DPS2X_ENABLE_AGRESSIVE_LOGS=OFF \
		-DFETCHCONTENT_SOURCE_DIR_RAYLIB=$(HOME)/git/halogen/build-render/_deps/raylib-src \
		-DFETCHCONTENT_FULLY_DISCONNECTED=ON $(DESKTOP_CMAKE_EXTRA)

desktop-build:
	ninja -C $(DESKTOP_BUILD) -j8 halogen-desktop

# Windows host with llvm-mingw clang (item 39b): same flags as winhost-*, separate build dir.
winhost-llvm-configure:
	cmake -S . -B $(WINHOST_LLVM_BUILD) -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/toolchain-llvm-mingw.cmake \
		-DCMAKE_BUILD_TYPE=Release -DSDL2_DIR=/mnt/c/SDL2-2.32.10/cmake \
		-DRECOMP_DIR=$(RECOMP_DIR) -DGRANITE_VULKAN_DXGI_INTEROP=OFF \
		-DPS2X_ENABLE_FFMPEG=OFF -DPS2X_ENABLE_DEBUG_UI=OFF -DPS2X_ENABLE_LTO=OFF \
		-DPS2X_ENABLE_SCCACHE=OFF -DPS2X_ENABLE_AGRESSIVE_LOGS=OFF \
		-DFETCHCONTENT_SOURCE_DIR_RAYLIB=$(HOME)/git/halogen/build-render/_deps/raylib-src \
		-DFETCHCONTENT_FULLY_DISCONNECTED=ON \
		-DHALOGEN_SYMBOL_ORDERING=$(HALOGEN_SYMBOL_ORDERING)

winhost-llvm-build:
	ninja -C $(WINHOST_LLVM_BUILD) -j8 halogen-windows-host

winhost-deploy:
	mkdir -p $(WINHOST_DEPLOY)/tests/fixtures
	cp $(WINHOST_BUILD)/halogen-windows-host.exe /mnt/c/SDL2-2.32.10/lib/x64/SDL2.dll $(WINHOST_DEPLOY)/
	if [ -f $(WINHOST_BUILD)/halogen-game.dll ]; then cp $(WINHOST_BUILD)/halogen-game.dll $(WINHOST_DEPLOY)/; fi
	cp hosts/desktop/play.bat hosts/desktop/play-original.bat hosts/desktop/play-kelethin.bat \
		hosts/desktop/play-cave.bat $(WINHOST_DEPLOY)/
	cp -r tests/fixtures/mc-empty $(WINHOST_DEPLOY)/tests/fixtures/

# Profile-guided gcc build (item 43): instrument, train on the laptop, rebuild with pgo-data/profile.
PGO_GEN_BUILD ?= build-winhost-pgogen
PGO_BUILD ?= build-winhost-pgo
PGO_PROFILE ?= $(CURDIR)/pgo-data/profile

winhost-pgo-gen:
	$(MAKE) winhost-configure WINHOST_BUILD=$(PGO_GEN_BUILD) WINHOST_CMAKE_EXTRA="-DHALOGEN_PGO=gen"
	ninja -C $(PGO_GEN_BUILD) -j16 halogen-windows-host

winhost-pgo-train:
	PGO_GEN_BUILD=$(PGO_GEN_BUILD) tools/pgo_train.sh $(PGO_TAG)

winhost-pgo:
	$(MAKE) winhost-configure WINHOST_BUILD=$(PGO_BUILD) \
		WINHOST_CMAKE_EXTRA="-DHALOGEN_PGO=use -DHALOGEN_PGO_DIR=$(realpath $(PGO_PROFILE)) $(PGO_CMAKE_EXTRA)"
	ninja -C $(PGO_BUILD) -j16 halogen-windows-host

winhost-pgo-all: winhost-pgo-gen winhost-pgo-train winhost-pgo

# Bring your own disc (item 47): game code as a module built on the user's machine.
WINHOST_MOD_BUILD ?= build-winhost-mod
RELEASE_OUT ?= build-release
RECOMP_WIN_BUILD := vendor/PS2Recomp/build-recomp-win
RECOMP_LINUX_BUILD := vendor/PS2Recomp/build-recomp
RECOMP_FLAGS := -DCMAKE_BUILD_TYPE=Release -DPS2X_BUILD_RUNTIME=OFF -DPS2X_BUILD_ANALYZER=OFF \
	-DPS2X_BUILD_TEST=OFF -DPS2X_BUILD_STUDIO=OFF

winhost-mod-configure:
	$(MAKE) winhost-llvm-configure WINHOST_LLVM_BUILD=$(WINHOST_MOD_BUILD)
	cmake -B $(WINHOST_MOD_BUILD) -DHALOGEN_GAME_MODULE=ON -DHALOGEN_GAME_MODULE_FALLBACK_DIR=

winhost-mod-build:
	ninja -C $(WINHOST_MOD_BUILD) -j8 halogen-windows-host recompiled_game

recomp-win:
	cmake -S vendor/PS2Recomp -B $(RECOMP_WIN_BUILD) -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/toolchain-llvm-mingw.cmake $(RECOMP_FLAGS)
	ninja -C $(RECOMP_WIN_BUILD) -j8 ps2_recomp

recomp-linux:
	cmake -S vendor/PS2Recomp -B $(RECOMP_LINUX_BUILD) -G Ninja $(RECOMP_FLAGS)
	ninja -C $(RECOMP_LINUX_BUILD) -j8 ps2_recomp

# The host exe and import library come from the module build; the game module is never packaged.
release-windows: recomp-win
	ninja -C $(WINHOST_MOD_BUILD) -j8 halogen-windows-host
	python3 tools/byod/package.py windows --build $(WINHOST_MOD_BUILD) \
		--recomp $(RECOMP_WIN_BUILD)/ps2xRecomp/ps2_recomp.exe \
		--sdl2 /mnt/c/SDL2-2.32.10/lib/x64/SDL2.dll --out $(RELEASE_OUT)
	python3 tools/release_check.py $(RELEASE_OUT)/halogen-windows-x86_64.zip

# Linux: the offscreen reference host from a module-mode build-render (developer release).
release-linux: recomp-linux
	cmake --build build-render -j8 --target halogen-render
	python3 tools/byod/package.py linux --build build-render \
		--recomp $(RECOMP_LINUX_BUILD)/ps2xRecomp/ps2_recomp --out $(RELEASE_OUT)
	python3 tools/release_check.py $(RELEASE_OUT)/halogen-linux-x86_64.tar.gz

release-macos:
	@echo "release-macos: not packaged yet; build halogen-render with -DHALOGEN_GAME_MODULE=ON on a Mac" \
		"and run tools/byod/package.py (setup already supports .dylib modules)"; exit 1
