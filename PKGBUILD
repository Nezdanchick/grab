pkgname=grab
pkgver=1.0
pkgrel=1
pkgdesc="Collect code context into the X11 clipboard"
arch=('x86_64')
license=('MIT')
depends=('libx11')
makedepends=('cmake')

build() {
    cmake -B build -S "$startdir" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr
    cmake --build build
}

package() {
    DESTDIR="$pkgdir" cmake --install build
}
