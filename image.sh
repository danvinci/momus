#!/bin/bash
# image.sh <folder> [compcert]: builds the image that the checks run in, as the folders usr, etc and opt for `bwrap --ro-bind`
# `compcert` adds CompCert, which is free for noncommercial use only and takes long to build
# a complete image stays as it is, and a changed script or another choice builds it again
# etc/momus/image holds the hash that stands for the image, and etc/momus/left-out names each tool that it lacks
# downloads stay in ~/.cache/momus/downloads, each under its hash
set -euo pipefail
export LC_ALL=C
umask 022

# every download: what needs it, its name, its SHA-256, and its address; BaseOS and AppStream are folders of AlmaLinux
pieces='
compcert bash              a598cb9f8f4eade9798ebbeb4d23d9e3f2964fdfc0ceaa1e91ad927cd0ea415a BaseOS/bash-5.2.26-6.el10.x86_64.rpm
compcert compcert          8150fe0f3afb88527a4f99dd4e44132e3d92567870f4cfb4952915eb932ced32 https://github.com/AbsInt/CompCert/archive/14d616046360a0b2611ebdfc2f98368af402e1f7.tar.gz
compcert coreutils-single  1e8003f0dacbd7e12d291b7142c4c8bb8e16e57b9518bc01239beb70fc45c6bb BaseOS/coreutils-single-9.5-14.el10_3.x86_64.rpm
compcert diffutils         5094ce1cca6f5538255a98f80e1b76f0965c1a4a5c84f6ec81e1375eea03eeea BaseOS/diffutils-3.10-8.el10.x86_64.rpm
compcert dune              93b4e7157f6ba8feb61cfc5f86008efd2c59037ba78a017d92b4abf30632348f https://github.com/ocaml/dune/releases/download/3.23.1/dune-3.23.1.tbz
compcert findlib           d6899935ccabf67f067a9af3f3f88d94e310075d13c648fa03ff498769ce039d https://github.com/ocaml/ocamlfind/archive/refs/tags/findlib-1.9.8.tar.gz
compcert findutils         06cf766ab6a801e1048eb7259104fa288addab40037d638cb2791593fcda00aa BaseOS/findutils-4.10.0-5.el10.x86_64.rpm
compcert gawk              eaade956b1bcffff1bed93a922b912f960cc999fd1507ba1193a5247f36a208d BaseOS/gawk-5.3.0-7.el10.x86_64.rpm
compcert gmp-devel         69d91d83d80f89b6ead2049f9f5902293753971a568d40eb8a395165d46e8c45 AppStream/gmp-devel-6.2.1-12.el10.x86_64.rpm
compcert grep              132f64dd2a4401d2708d182aaef60d047145aca81650dddb7ebed0468a95a016 BaseOS/grep-3.11-10.el10.x86_64.rpm
compcert libacl            a9a1218794a7b8e02750fe3c5e818d4baeba515a0574ffcc79b58dac654e9df1 BaseOS/libacl-2.4.0-2.el10.x86_64.rpm
compcert libattr           9d7df3d7ab5377621f43beeefe14c0f139fc87409fd0f75a8f0689cd8557b1af BaseOS/libattr-2.6.0-2.el10.x86_64.rpm
compcert libcap            2bb2467b3dee92f3444953ff2bf55f9d4eddbb9831776a6bcf516cd2773b6408 BaseOS/libcap-2.69-7.el10_2.1.x86_64.rpm
compcert libselinux        1af436ce99510eb29425f15c4d71907c2b5a59b1bde2e8aa9f222d27e333014b BaseOS/libselinux-3.11-2.el10.x86_64.rpm
compcert m4                86875f7b4b35840d96f42c1cb13bd1de8d76e363cce4b596c42e02201a53ae7f AppStream/m4-1.4.19-11.el10.x86_64.rpm
compcert make              ac4ef0ec3add180db4a827647709fc3ffadf8a585fc97e54529887917c1b9c3d BaseOS/make-4.4.1-9.el10.x86_64.rpm
compcert menhir            69f0414b047d1d5b3507eb8277cd328a60d430bdff51de912b47adb2c25de4f3 https://gitlab.inria.fr/fpottier/menhir/-/archive/20260209/archive.tar.gz
compcert ocaml             71415c000ebfce604defafaa584ab5ed10ad81ff180897db4e6fea8dac6e4b0d https://github.com/ocaml/ocaml/releases/download/4.14.4/ocaml_4.14.4.tar.gz
compcert openssl-libs      dac75c0c316ef2c71ac34d1414b63013512d9a4afffbdc8cbef21eb7a11c3883 BaseOS/openssl-libs-3.5.10-1.el10_3.alma.1.x86_64.rpm
compcert pcre2             0ee922d832cf41996bdb119473405efa3710da35caf9e1c0bb9e781740432b31 BaseOS/pcre2-10.44-1.5.el10_2.x86_64.rpm
compcert readline          910e949e947f555393831eb5f8e0a44bc79a8902f45f215dd69463182d73a368 BaseOS/readline-8.2-11.el10.x86_64.rpm
compcert rocq              2a621ecc471b55484bf4728d2c6ca3c155d7bf9775183a48520b0c65492e90d3 https://github.com/rocq-prover/rocq/releases/download/V9.2.1/rocq-9.2.1.tar.gz
compcert rocq-stdlib       f2ee1cb0b9af3e7b20625f0e9ec4becb7a27bb453d53b9bc0ea3d67bc8b3142c https://github.com/coq/stdlib/releases/download/V9.2.0/stdlib-9.2.0.tar.gz
compcert sed               31ac6bc9ce122a053e4bfc130efb2e229b9ee3057a849ba11de66cbeeea629dd BaseOS/sed-4.9-5.el10.x86_64.rpm
compcert zarith            5db9dcbd939153942a08581fabd846d0f3f2b8c67fe68b855127e0472d4d1859 https://github.com/ocaml/Zarith/archive/release-1.14.tar.gz
image    arm               463df9665c246fa13bab2102115bbf83440661b6eb70b44f3dfd4712ca30037a https://gitlab.arm.com/api/v4/projects/10698/packages/generic/gnu-toolchain/15.3.rel2/arm-gnu-toolchain-15.3.rel2-x86_64-arm-none-eabi.tar.xz
image    binutils          e0f07a2632bbb9cac5e036951e4791b1fb8a1f21a062ed2daf9d771e6f725a04 BaseOS/binutils-2.41-66.el10_3.alma.1.x86_64.rpm
image    cbmc              b3721aa541038384d7801ea3aeabbcddc3e8845ac8f1cbff637cf8dec7481ac8 https://github.com/diffblue/cbmc/releases/download/cbmc-6.11.0/ubuntu-24.04-cbmc-6.11.0-Linux.deb
image    clang             eb9ae10c8b300470b717de7b8bfd26d945fec94647d8c260f6e7e046c9e77aca AppStream/clang-22.1.8-1.el10.alma.1.x86_64.rpm
image    clang-libs        314ffe705b8731099a3d958e3469ff2bdf9432e3a87b8363b790244d4b25be4c AppStream/clang-libs-22.1.8-1.el10.alma.1.x86_64.rpm
image    clang-tidy        c3107384835f788768f614db610e87fba7077f125ca950eb02a78bab0a308065 https://github.com/llvm/llvm-project/releases/download/llvmorg-23.1.5/LLVM-23.1.5-Linux-X64.tar.zst
image    compiler-rt       e851ba28cc2b4bd2fb255740a67b29e194db1b347787cfe8f570a862781e17c0 AppStream/compiler-rt-22.1.8-1.el10.alma.1.x86_64.rpm
image    cpp               b1933e210dd3dbd022618aa62d79abdcd3459183b8077a2216ada0afd5068a6e AppStream/cpp-14.4.1-5.el10_3.alma.3.x86_64.rpm
image    cppcheck          b90bf033b16e28332cd2f1b65aa79b93d3f408be034ea64031a70aa2c4d912c0 https://github.com/danmar/cppcheck/archive/b2fa303dfc82a80cb8a019a04165c41e0c3a72c1.tar.gz
image    esbmc             be4211990400420895772e63d2fa060cfd13dbe7cb5b66e2525b01996b09bed6 https://github.com/esbmc/esbmc/releases/download/v9.0/esbmc-linux.zip
image    frama-c           7769b05cddf61c4f5bb16d99ad0b7fbc2b6e4c02c5948fedf3eacff99f1830d9 https://www.frama-c.com/download/frama-c-linux-x86-64-34.0-Selenium.run
image    gcc               ac962c5a87dc52dd3503496facf5027e211a4921ecf8cde740a6ceb5c038f41f AppStream/gcc-14.4.1-5.el10_3.alma.3.x86_64.rpm
image    gcc-c++           1783c7662f0d283a5c0c11f3a935884b9af16c0277126201ff33c3abc4b21572 AppStream/gcc-c++-14.4.1-5.el10_3.alma.3.x86_64.rpm
image    glibc             5432d021f1ff6b059710d04631578b8dea71e989aa786f03a7cf6428193957a7 BaseOS/glibc-2.39-147.el10_3.3.alma.1.x86_64.rpm
image    glibc-devel       bfaf598b25802daf401574ec5cde68748f95006e24e86d9f61dac37aa159112b AppStream/glibc-devel-2.39-147.el10_3.3.alma.1.x86_64.rpm
image    gmp               ecc9d7c8a2eb5d0601059f8c05db68113f9f2b7b781eaa665d66bfadd2d8618d BaseOS/gmp-6.2.1-12.el10.x86_64.rpm
image    jansson           3bea6d84f48f17f971c17b124bc6088f8c0b481e63c646303d8445ebac374c65 BaseOS/jansson-2.14-3.el10.x86_64.rpm
image    kernel-headers    bf96d6163c3032ace5ea11969f958cb4b4a4e2cc0a723d6b9501fe232f4d0961 AppStream/kernel-headers-6.12.0-264.29.1.el10_3.x86_64.rpm
image    libedit           72fe60ed7d94269f37b81d05b4b38f20458642740f7817def4c8e89ece227438 BaseOS/libedit-3.1-52.20230828cvs.el10.x86_64.rpm
image    libffi            594461356e15321fff77fcbca03f1a35b4fce72b55d9428006d75c13f9bf2431 BaseOS/libffi-3.4.4-10.el10.x86_64.rpm
image    libgcc            355fbb51db869514033fc7f328b3f68ee887a5f7bf5ad5e8451177db1be3a3a4 BaseOS/libgcc-14.4.1-5.el10_3.alma.3.x86_64.rpm
image    libmpc            f16c98ad340aa2322094a6c7c5c26d62a4e03f3c950dc108061792d0aea0b41e AppStream/libmpc-1.3.1-7.el10.x86_64.rpm
image    libstdc++         0c3879eecb93422fcb70b120d9c60f1d4e6cbf491dc8e4bf76eb5578304fd0dd BaseOS/libstdc++-14.4.1-5.el10_3.alma.3.x86_64.rpm
image    libstdc++-devel   9dadebf94d6d7619e790bd8d3eab91b518fb0feffc80eb354fc479b1369453f4 AppStream/libstdc++-devel-14.4.1-5.el10_3.alma.3.x86_64.rpm
image    libxml2           5fb5785ef6542c8c6ac06a1660eab2def35fd9a0fe6ca26489c8cc7de3f04f46 BaseOS/libxml2-2.12.5-15.el10_3.3.x86_64.rpm
image    libzstd           ce86da37bfb9010da592a5e137eca75b2f661e4865f179497e3d5072fbf9063b BaseOS/libzstd-1.5.5-9.el10_3.1.x86_64.rpm
image    llvm              3a03656d686fd72c8205713cea7c888c559fb4d46f2c8890b17ee9614c1edfe5 AppStream/llvm-22.1.8-1.el10.alma.1.x86_64.rpm
image    llvm-libs         cfb96ea6df40f9611ee3934b5ccc85c65ae3f784af7bd5321eab0b2adf2f7961 AppStream/llvm-libs-22.1.8-1.el10.alma.1.x86_64.rpm
image    mpfr              0feb63dd6924723b47d3a945e4100ec65219e5073d0db3f662b4c7f70994143e BaseOS/mpfr-4.2.1-8.el10.x86_64.rpm
image    ncurses-libs      7eb062ca48103f834599a4d57185cc280b8ca79298d5d52637a2390e2fc6b00f BaseOS/ncurses-libs-6.4-15.20240127.el10_1.x86_64.rpm
image    qemu              203dc2c71e25fcf97b95181328e9b888cc8092ff404bffd4d267b9defabcb698 https://github.com/xpack-dev-tools/qemu-arm-xpack/releases/download/v9.2.4-1/xpack-qemu-arm-9.2.4-1-linux-x64.tar.gz
image    util-linux        2a84c28ccb0ab6c414c82d0a82497133d4debab9e209407d0c91cbba7641efe9 BaseOS/util-linux-2.40.2-24.el10_3.24.x86_64.rpm
image    xz-libs           8e73fb0c670bbf601766d294575983d5dbcb40df6237133b6a668104c0f4e226 BaseOS/xz-libs-5.6.2-5.el10.x86_64.rpm
image    zlib-ng-compat    a9e89face27ae0102c5047ee6f1439be26b657a458bee1aaf01e1281b19f2a92 BaseOS/zlib-ng-compat-2.2.3-3.el10_1.x86_64.rpm
'
# AlmaLinux moves a release from the first address to the second when the next one appears
almalinux=(https://repo.almalinux.org/almalinux/10.3 https://vault.almalinux.org/10.3)
# what stays in usr/bin; the packages bring some hundred more, with shells and Python scripts among them
programs=(as clang clang++ g++ gcc ld ld.bfd llvm-cov llvm-profdata llvm-symbolizer nm setarch)
# what stays out of the packages: texts, link-time optimization, a library for editors, and settings, of which clang's would ask for a second gcc
unwanted=('./etc/*' './usr/lib/.build-id*' './usr/lib/clang/*/bin*' './usr/lib64/libclang.so*' './usr/lib64/llvm[0-9]*' './usr/libexec/gcc/*/lto1' './usr/sbin*' './usr/share*' './var*')
# CompCert is built for one processor
chip=(-mthumb -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard)

stop() {                                             # stop <reason>
  echo "image.sh: $1" >&2
  exit 1
}

download() {                                         # download <file> <address>...: from the first address that has it
  local address
  for address in "${@:2}"; do
    if curl --fail --location --proto '=https' --retry 3 --silent --show-error --output "$1" "$address"; then
      return
    fi
  done
  stop "cannot download ${*:2}"
}

fetch() {                                            # fetch <name> <SHA-256> <address>: compares what is already there as well
  local file=$downloads/$2
  local addresses=("$3")
  local found
  if [[ $3 == *.rpm ]]; then
    addresses=("${almalinux[@]/%//${3%%/*}/x86_64/os/Packages/${3#*/}}")
  fi
  if [ ! -e "$file" ]; then
    download "$file.part" "${addresses[@]}"
    mv "$file.part" "$file"
  fi
  found=$(sha256sum < "$file")
  found=${found%% *}
  if [ "$found" != "$2" ]; then
    mv "$file" "$file.wrong"
    stop "$1 has the SHA-256 $found, and the list says $2; it is kept as $file.wrong"
  fi
}

file_of() {                                          # file_of <name>
  awk -v name="$1" -v folder="$downloads" '$2 == name { print folder "/" $3 }' <<< "$pieces"
}

unpack_package() {                                   # unpack_package <SHA-256> <folder> [patterns of what stays out]
  local but=()
  if [ "$#" -gt 2 ]; then
    but=(--nonmatching "${@:3}")
  fi
  rpm2cpio "$downloads/$1" | cpio --extract --make-directories --preserve-modification-time --quiet --directory="$2" "${but[@]}"
}

unpack_source() {                                    # unpack_source <name> <folder>
  mkdir -p "$2"
  tar -xf "$(file_of "$1")" -C "$2" --strip-components=1
}

new_tree() {                                         # new_tree <folder>: libgcc writes to lib64, which is a link in AlmaLinux too
  mkdir -p "$1"/{etc,opt,usr/bin,usr/lib,usr/lib64}
  ln -s usr/lib64 "$1/lib64"
}

inside() {                                           # inside <tree> <folder> <command>...: starts it in <folder>, where it sees that and the tree only
  bwrap --unshare-all --die-with-parent --clearenv --setenv PATH /usr/bin --setenv HOME /tmp --setenv LC_ALL C \
    --ro-bind "$1/usr" /usr --ro-bind "$1/etc" /etc --ro-bind "$1/opt" /opt \
    --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
    --proc /proc --dev /dev --tmpfs /tmp --bind "$2" /work --chdir /work "${@:3}"
}

add_packages() {
  local use name sum address
  while read -r use name sum address; do
    if [[ $use == image && $address == *.rpm ]]; then
      unpack_package "$sum" "$image" "${unwanted[@]}"
    fi
  done <<< "$pieces"
  ln -sf ld.bfd "$image/usr/bin/ld"                  # the package leaves this to a script of its own
}

drop_programs() {                                    # comes last, because the steps before it use some of them
  local program
  programs+=("$(readlink "$image/usr/bin/clang")")   # clang is a link to a program whose name holds the version
  for program in "$image"/usr/bin/*; do
    if [[ " ${programs[*]} " != *" ${program##*/} "* ]]; then
      rm "$program"
    fi
  done
  for program in "${programs[@]}"; do
    if [ ! -x "$image/usr/bin/$program" ]; then
      stop "no package holds usr/bin/$program"
    fi
  done
}

add_arm() {                                          # for C only, and for every Arm processor that the compiler knows
  mkdir "$image/opt/arm"
  tar -xf "$(file_of arm)" -C "$image/opt/arm" --strip-components=1 --wildcards \
    --exclude='*/c++' --exclude='*/cc1plus' --exclude='*/f951' --exclude='*/install-tools' --exclude='*/libgfortran*' --exclude='*/libstdc++*' \
    --exclude='*/libsupc++*' --exclude='*/lto1' --exclude='*/plugin' \
    '*/arm-none-eabi/bin/as' '*/arm-none-eabi/bin/ld' '*/arm-none-eabi/bin/nm' '*/arm-none-eabi/bin/objdump' \
    '*/arm-none-eabi/include' '*/arm-none-eabi/lib' '*-arm-none-eabi/lib' '*-arm-none-eabi/libexec' \
    '*/bin/arm-none-eabi-gcc' '*/bin/arm-none-eabi-gdb' '*/bin/arm-none-eabi-ld' '*/bin/arm-none-eabi-nm' '*/bin/arm-none-eabi-objdump'
}

add_cbmc() {
  mkdir "$image/opt/cbmc"
  ar p "$(file_of cbmc)" data.tar.gz | tar -xz -C "$image/opt/cbmc" --strip-components=2 ./usr/bin/cbmc
}

add_clang_tidy() {                                   # AlmaLinux's own is a version older, and skips each rule of ours that it does not know
  mkdir "$image/opt/clang-tidy"
  zstd --decompress --stdout --long=30 "$(file_of clang-tidy)" |
    tar -x -C "$image/opt/clang-tidy" --strip-components=1 --wildcards '*/bin/clang-tidy' '*/lib/clang/*/include'
}

add_esbmc() {
  mkdir -p "$image/opt/esbmc/bin"
  unzip -q -j "$(file_of esbmc)" release/bin/esbmc -d "$work/esbmc"
  inside "$image" "$work/esbmc" strip --strip-debug esbmc      # three quarters of the file serve only its own debugging
  mv "$work/esbmc/esbmc" "$image/opt/esbmc/bin"
}

add_frama_c() {                                      # its installer is a shell script with an archive behind it, and says how long the script is
  local file script_lines
  file=$(file_of frama-c)
  script_lines=$(head -n 40 "$file" | sed -n 's/^skip="\([0-9]*\)"$/\1/p')
  mkdir "$image/opt/frama-c"
  tail -n "+$(( ${script_lines:?} + 1 ))" "$file" | tar -xz -C "$image/opt/frama-c" \
    --exclude='*.exe' --exclude='*/why3-call-pvs' --exclude='./lib/frama-c/gui' --exclude='./lib/frama-c/lib' \
    ./bin/frama-c ./bin/libgmp.so.10 ./bin/libz.so.1 ./lib ./share/frama-c/share
}

add_qemu() {
  mkdir "$image/opt/qemu"
  tar -xf "$(file_of qemu)" -C "$image/opt/qemu" --strip-components=1 --wildcards '*/bin/qemu-system-arm' '*/libexec'
}

add_cppcheck() {                                     # its makers publish no program for Linux, so the image's own g++ builds it
  local source=$work/cppcheck
  local options=(-std=c++11 -O2 -DNDEBUG -Wno-multichar '-DFILESDIR="/opt/cppcheck"' -Ilib -Ifrontend
    -isystem externals/picojson -isystem externals/simplecpp -isystem externals/tinyxml2)
  local files
  unpack_source cppcheck "$source"
  files=$(cd "$source" && printf '%s\n' cli/*.cpp frontend/*.cpp lib/*.cpp externals/*/*.cpp)
  export -f inside
  # shellcheck disable=SC2016                        # the inner shell reads these names
  xargs -P "$(nproc)" -I {} bash -c 'inside "$@"' _ "$image" "$source" g++ "${options[@]}" -c {} -o {}.o <<< "$files"
  # shellcheck disable=SC2086                        # one word for each file
  inside "$image" "$source" g++ ${files//.cpp/.cpp.o} -o cppcheck
  install -D "$source/cppcheck" "$image/opt/cppcheck/bin/cppcheck"
  install -D -m 644 "$source/cfg/std.cfg" "$image/opt/cppcheck/cfg/std.cfg"
}

build_compcert() {                                   # build_compcert <option for the processor>...: runs inside, over the sources in /work
  local tools=/work/tools
  local arm=/opt/arm/bin/arm-none-eabi-
  local jobs preprocess settings
  jobs=$(nproc)
  export PATH=$tools/bin:$PATH OCAMLPATH=$tools/lib
  cd /work/ocaml
  ./configure --prefix="$tools"
  make -j"$jobs"
  make install
  cd /work/dune
  ocaml boot/bootstrap.ml -j "$jobs"
  install _boot/dune.exe "$tools/bin/dune"
  cd /work/findlib
  ./configure -bindir "$tools/bin" -sitelib "$tools/lib" -mandir "$tools/man" -config "$tools/lib/findlib.conf" -no-custom -no-camlp4
  make all opt
  make install
  cd /work/zarith
  ./configure
  make
  make install
  cd /work/menhir
  dune build -p menhirLib,menhirSdk,menhirCST,menhirGLR,menhir -j "$jobs"
  dune install -p menhirLib,menhirSdk,menhirCST,menhirGLR,menhir --prefix "$tools"
  cd /work/rocq
  ./configure -release -prefix "$tools" -libdir "$tools/lib/coq" -native-compiler no
  dune build -p rocq-runtime -j "$jobs" @install
  dune install -p rocq-runtime --prefix "$tools"
  make dunestrap COQ_SPLIT=1 DUNESTRAPOPT='-p rocq-core'      # looks for the part that was just installed
  dune build -p rocq-core -j "$jobs" @install
  dune install -p rocq-core --prefix "$tools"
  cd /work/rocq-stdlib
  make -j "$jobs"
  make install

  cd /work/compcert
  # a forged proof needs one of these switches, so the source must hold none
  if grep -rnE 'Unset (Universe|Guard|Positivity) Checking|bypass_check' --include='*.v' --include='*.vp' --include='*.vy' .; then
    echo "the source turns off a check of the prover"
    return 1
  fi
  ./configure -prefix /work/done -toolprefix "$arm" armv7m-eabihf
  # configure names no processor to gcc, which would then pick the headers of its default chip
  preprocess=$(sed -n 's/^CPREPRO_OPTIONS=//p' Makefile.config)
  settings=("CPREPRO_OPTIONS=$* $preprocess" "CASM_OPTIONS=$* -c" "CASMRUNTIME=${arm}gcc $* -c" "CLINKER_OPTIONS=$*")
  make -j"$jobs" "${settings[@]}" all
  make "${settings[@]}" check-admitted
  make "${settings[@]}" check-proof
  make "${settings[@]}" install
}

add_compcert() {
  local tree=$work/tree
  local sources=$work/compcert
  local log=$folder.compcert.log
  local use name sum address
  new_tree "$tree"
  while read -r use name sum address; do
    if [[ $address == *.rpm ]]; then
      unpack_package "$sum" "$tree"
    elif [ "$use" = compcert ]; then
      unpack_source "$name" "$sources/$name"
    fi
  done <<< "$pieces"
  ln -sf ld.bfd "$tree/usr/bin/ld"
  unpack_source arm "$tree/opt/arm"
  if ! inside "$tree" "$sources" bash -c "set -euo pipefail; $(declare -f build_compcert); build_compcert ${chip[*]}" > "$log" 2>&1; then
    stop "cannot build CompCert, see $log"
  fi
  mkdir "$image/opt/compcert"
  cp -r "$sources/done"/{bin,lib,share} "$image/opt/compcert"
}

try_programs() {                                     # each one has to start with nothing but the image around it
  local program
  for program in "$image"/usr/bin/* "$image"/opt/*/bin/*; do
    if [[ $program == *.so.* ]]; then
      continue
    fi
    if ! inside "$image" "$work" "${program#"$image"}" --version > "$work/said" 2>&1; then
      stop "${program#"$image"} does not start: $(head -n 3 "$work/said")"
    fi
  done
}

folder=$(realpath -m "${1:?the folder for the image}")
choice=${2:-}
if [[ $# -gt 2 || ! $choice =~ ^(compcert)?$ ]]; then
  stop "usage: image.sh <folder> [compcert]"
fi
whole=$(sha256sum <<< "$(cat "$0") $choice")         # the steps count as well, because they shape the image as much as the list
whole=${whole%% *}
if [ -e "$folder/etc/momus/image" ]; then
  if [ "$(cat "$folder/etc/momus/image")" = "$whole" ]; then
    echo "$folder is complete"
    exit
  fi
elif [ -n "$(ls -A "$folder" 2> /dev/null)" ]; then
  stop "$folder holds something else than an image"
fi
for program in ar awk bwrap bzip2 cpio curl gzip rpm2cpio tar unzip xz zstd; do
  if ! command -v "$program" > /dev/null; then
    stop "the machine lacks $program"
  fi
done

downloads=$HOME/.cache/momus/downloads
mkdir -p "$downloads" "$(dirname "$folder")"
while read -r use name sum address; do
  if [[ $use == image || $use == "${choice:-none}" ]]; then
    fetch "$name" "$sum" "$address"
  fi
done <<< "$pieces"

work=$(mktemp -d "$folder.XXXXXX")                   # beside the folder, so that the finished image moves there in one step
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
image=$work/image
new_tree "$image"
add_packages
add_arm
add_cbmc
add_clang_tidy
add_esbmc
add_frama_c
add_qemu
add_cppcheck
if [ "$choice" = compcert ]; then
  add_compcert
fi
drop_programs
try_programs
mkdir "$image/etc/momus"
if [ "$choice" = compcert ]; then
  : > "$image/etc/momus/left-out"
else
  echo compcert > "$image/etc/momus/left-out"
fi
echo "$whole" > "$image/etc/momus/image"
if [ -e "$folder" ]; then
  mv "$folder" "$work/old"
fi
mv "$image" "$folder"
echo "$folder is built"
