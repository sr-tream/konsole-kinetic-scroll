# Maintainer: sr_team <sr_team@sr.team>

pkgname=konsole-kinetic-scroll
pkgver=26.12.0
pkgrel=1
pkgdesc='Konsole plugin: kinetic (inertial) scrolling with a touchpad'
arch=('x86_64' 'x86_64_v3' 'x86_64_v4' 'aarch64' 'armv7h' 'armv6h' 'riscv64')
url='https://github.com/sr-tream/konsole-kinetic-scroll'
license=('MIT')
depends=('konsole' 'qt6-base' 'kconfig' 'kcoreaddons' 'ki18n' 'kxmlgui' 'wayland')
makedepends=('cmake' 'extra-cmake-modules' 'git' 'wayland-protocols')
source=("git+${url}.git")
sha256sums=('SKIP')

pkgver() {
    # The plugin links against the versioned libraries of the installed
    # konsole, and is ignored by any other release.
    pacman -Q konsole | awk '{print $2}' | cut -d- -f1
}

build() {
    cd "${srcdir}/${pkgname}"
    # pkgver() runs after prepare(), so this has to happen here
    if [[ "$(git -C konsole-src describe --tags 2>/dev/null)" != "v${pkgver}" ]]; then
        rm -rf konsole-src
        git clone --depth=1 --branch "v${pkgver}" \
            https://invent.kde.org/utilities/konsole.git konsole-src
    fi

    cmake -B build -S . \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DBUILD_TESTING=OFF \
        -DKONSOLE_SOURCE_DIR="${PWD}/konsole-src"
    cmake --build build
}

package() {
    cd "${srcdir}/${pkgname}"
    DESTDIR="${pkgdir}" cmake --install build
    install -Dm644 LICENSE "${pkgdir}/usr/share/licenses/${pkgname}/LICENSE"
}
