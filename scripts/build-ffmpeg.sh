#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# CartoonForge Studio - the FFmpeg that ships with the app (TD-042).
#
# A small LGPL-2.1 FFmpeg with only what the app uses, built with MinGW-w64
# GCC (MSYS2 UCRT64) into one static ffmpeg.exe: no GPL parts, no "nonfree"
# parts and no OpenH264 (KI-012). H.264 is encoded by Windows itself
# (h264_mf, Media Foundation). WebM uses libvpx (VP9) and libopus, both
# BSD-licensed, linked statically (TD-051); ProRes is FFmpeg's own.
# MSVC 14.44 cannot compile it: the compiler crashes on libavformat/cbs.c.
#
# Run from an MSYS2 UCRT64 shell with gcc, make, nasm and pkgconf installed
# (pacman -S mingw-w64-ucrt-x86_64-gcc make nasm pkgconf diffutils
#  mingw-w64-ucrt-x86_64-libvpx mingw-w64-ucrt-x86_64-opus);
# scripts\build-ffmpeg.bat does that.
#
# Usage: build-ffmpeg.sh <ffmpeg source folder> <install folder>
# ---------------------------------------------------------------------------
set -euo pipefail

SRC="$1"
PREFIX="$2"

cd "$SRC"
[ -f ffbuild/config.mak ] && make distclean >/dev/null 2>&1 || true

./configure \
    --arch=x86_64 --target-os=mingw32 \
    --prefix="$PREFIX" \
    --disable-everything --disable-autodetect \
    --enable-libvpx --enable-libopus --pkg-config-flags=--static \
    --disable-shared --enable-static --extra-ldflags=-static \
    --disable-debug --disable-doc --disable-network \
    --disable-ffplay --disable-ffprobe --enable-ffmpeg \
    --enable-w32threads --enable-mediafoundation --enable-d3d11va --enable-x86asm \
    --enable-avcodec --enable-avformat --enable-avfilter --enable-swscale --enable-swresample --disable-avdevice \
    --enable-protocol=file,pipe \
    --enable-demuxer=rawvideo,wav,w64,mp3,ogg,flac,aac,ac3,mov,matroska,avi,mpegts,mpegps,aiff,asf,gif,image2,image2pipe,h264,hevc,m4v,ivf,flv \
    --enable-muxer=mp4,mov,webm,matroska,gif,image2,image2pipe,pcm_f32le,pcm_s16le,wav,null \
    --enable-decoder=rawvideo,ppm,bmp,gif,mjpeg,h264,hevc,mpeg4,mpeg1video,mpeg2video,h263,msmpeg4v2,msmpeg4v3,vp8,vp9,theora,flv,wmv1,wmv2 \
    --enable-decoder=libvpx_vp9,prores,png \
    --enable-decoder=pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_f32le,pcm_f64le,pcm_u8,pcm_alaw,pcm_mulaw \
    --enable-decoder=aac,aac_latm,mp1,mp2,mp3,mp3float,vorbis,opus,flac,alac,ac3,eac3,wmav1,wmav2,adpcm_ima_wav,adpcm_ms \
    --enable-encoder=h264_mf,aac,gif,ppm,rawvideo,pcm_f32le,pcm_s16le,wrapped_avframe \
    --enable-encoder=libvpx_vp9,libopus,prores_ks,png \
    --enable-parser=h264,hevc,aac,aac_latm,mpegaudio,vorbis,opus,flac,ac3,vp8,vp9,mpeg4video,mpegvideo,mjpeg,gif \
    --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc,extract_extradata,vp9_superframe_split,null \
    --enable-filter=scale,fps,split,palettegen,paletteuse,format,null,anull,aresample,aformat,setpts,asetpts,trim,atrim,copy,acopy,pad,crop,transpose,hflip,vflip,alphaextract

make -j"$(nproc)"
make install
strip "$PREFIX/bin/ffmpeg.exe"

"$PREFIX/bin/ffmpeg.exe" -hide_banner -buildconf > "$PREFIX/BUILD-CONFIGURATION.txt"
cp COPYING.LGPLv2.1 "$PREFIX/COPYING.LGPLv2.1.txt"
# The libraries linked in (BSD-3): their licences go with the program.
HERE="$(cd "$(dirname "$0")" && pwd)"
cp "$HERE/../installer/licenses/libvpx-LICENSE.txt" "$PREFIX/LICENSE-libvpx.txt"
cp "$HERE/../installer/licenses/libvpx-PATENTS.txt" "$PREFIX/PATENTS-libvpx.txt"
cp /ucrt64/share/licenses/opus/COPYING "$PREFIX/LICENSE-opus.txt"
echo "FFmpeg built into $PREFIX"
