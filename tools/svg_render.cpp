// SPDX-License-Identifier: GPL-3.0-or-later
//
// kp-svg-render — rasterise an SVG with Qt's image plugin (the same path the
// app uses for its icon):   kp-svg-render <in.svg> <size> <out.png>
#include <QGuiApplication>
#include <QImageReader>
#include <QImage>
#include <cstdio>

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s <in.svg> <size> <out.png>\n", argv[0]);
        return 2;
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QImageReader reader(QString::fromLocal8Bit(argv[1]));
    const int size = std::atoi(argv[2]);
    reader.setScaledSize(QSize(size, size));
    const QImage img = reader.read();
    if (img.isNull()) {
        std::fprintf(stderr, "read failed: %s\n", qPrintable(reader.errorString()));
        return 1;
    }
    return img.save(QString::fromLocal8Bit(argv[3])) ? 0 : 1;
}
