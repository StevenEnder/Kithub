#!/bin/sh
# 开发期运行脚本：编译 + 让应用在未安装状态下也能找到 .rc、desktop 与图标。
# 用法：./run.sh [应用参数]
set -e
cd "$(dirname "$0")"

if [ ! -f build/build.ninja ]; then
    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
fi
cmake --build build

# KXmlGui 通过 QStandardPaths 找 share/<应用名>/*.rc —— 把 build/share 加进搜索路径即可
export XDG_DATA_DIRS="$PWD/build/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
exec "./build/bin/kithub" "$@"
