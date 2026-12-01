/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* This is part of GMAN, a RenderMan-compatible renderer.
 *
 * Copyright (c) 2026 John Cairns <john@2ad.com>
 */

/*
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA
 */

/*
 * A partly opaque quadric before a red opaque quad composites exactly once
 * wherever the surface is, its seam and its poles included. Each fixture is
 * tests/rib/zbuffercomposite.rib's frame (200 x 200, one sample per pixel,
 * ambient light 1, matte, Os 0.5, Cs green) with one primitive at the origin,
 * so Ci is Os * Cs and a pixel reads Ci + (1 - Os) * red per layer: two layers
 * of the full sphere give (0.25, 0.75, 0, 1), one layer of the disk, the
 * paraboloid and the one-sided sphere give (0.5, 0.5, 0, 1). The axis of the
 * sphere and the paraboloid is the camera's, so both poles project to the
 * image centre and the u = 0 meridian to one image radius. Every pixel within
 * 0.8 of the silhouette's radius of the centre reads the expectation within 3
 * counts, whatever renderer the second argument names; a pixel outside that is
 * a sample composited a second time or not at all.
 *
 * The one-sided sphere is a z-buffer case: the ray tracer does not read
 * RiSides and reads two layers on it. The texture fixture, a full Disk under
 * a checker map, reads the last strip of the disk, between u = 15/16 and
 * u = 1, at the texel its own s names: the closing column shades at u = 1, not
 * as a copy of the first column.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <format>
#include <string>

#include <tiffio.h>

#include "check.h"
#include "checkertexture.h"
#include "goldenimage.h"
#include "rungman.h"

namespace {

constexpr std::uint32_t kImageSize = 200;
constexpr double kCentre = 100.0;
constexpr double kInterior = 0.8;
constexpr int kTolerance = 3;
constexpr int kTextureTolerance = 8;
constexpr int kLitGreen = 30;
constexpr double kMinimumRadius = 40.0;
constexpr double kFullScale = 255.0;
constexpr double kAmbient = 0.3;
constexpr std::uint32_t kStripColumn = 115;
constexpr std::uint32_t kLastStripRow = 103;
constexpr std::uint32_t kFirstStripRow = 97;

struct Rgba {
  double red;
  double green;
  double blue;
  double alpha;
};

constexpr Rgba kTwoLayers = {0.25 * kFullScale, 0.75 * kFullScale, 0.0, kFullScale};
constexpr Rgba kOneLayer = {0.5 * kFullScale, 0.5 * kFullScale, 0.0, kFullScale};

Rgba pixelOf(GmanImage const& image, std::uint32_t column, std::uint32_t row) {
  const auto pixel = image.at(column, row);
  return {static_cast<double>(TIFFGetR(pixel)), static_cast<double>(TIFFGetG(pixel)),
          static_cast<double>(TIFFGetB(pixel)), static_cast<double>(TIFFGetA(pixel))};
}

bool within(Rgba const& measured, Rgba const& expected, int tolerance) {
  return std::fabs(measured.red - expected.red) <= tolerance &&
         std::fabs(measured.green - expected.green) <= tolerance &&
         std::fabs(measured.blue - expected.blue) <= tolerance &&
         std::fabs(measured.alpha - expected.alpha) <= tolerance;
}

std::string describe(Rgba const& pixel) {
  return std::format("({}, {}, {}, {})", pixel.red, pixel.green, pixel.blue, pixel.alpha);
}

double distanceFromCentre(std::uint32_t column, std::uint32_t row) {
  return std::hypot(column + 0.5 - kCentre, row + 0.5 - kCentre);
}

double silhouetteRadius(GmanImage const& image) {
  auto radius = 0.0;
  for (std::uint32_t row = 0; row < kImageSize; ++row) {
    for (std::uint32_t column = 0; column < kImageSize; ++column) {
      if (TIFFGetG(image.at(column, row)) > kLitGreen) {
        radius = std::max(radius, distanceFromCentre(column, row));
      }
    }
  }
  return radius;
}

struct Misses {
  int count = 0;
  std::uint32_t column = 0;
  std::uint32_t row = 0;
};

Misses interiorMisses(GmanImage const& image, double radius, Rgba const& expected) {
  Misses misses;
  for (std::uint32_t row = 0; row < kImageSize; ++row) {
    for (std::uint32_t column = 0; column < kImageSize; ++column) {
      if (distanceFromCentre(column, row) > kInterior * radius ||
          within(pixelOf(image, column, row), expected, kTolerance)) {
        continue;
      }
      if (misses.count++ == 0) {
        misses.column = column;
        misses.row = row;
      }
    }
  }
  return misses;
}

void checkComposite(std::string const& gman, std::string const& ribDir, std::string const& renderer,
                    std::string const& name, Rgba const& expected) {
  const auto label = std::format("{}, {}", renderer, name);
  std::remove(std::format("diceweld_{}.tif", name).c_str());
  const auto run = runGman(gman, {"-r", renderer, std::format("{}/diceweld_{}.rib", ribDir, name)});
  check(run.exitStatus == 0, label + ": renders");

  const auto image = readGmanTIFF(std::format("diceweld_{}.tif", name));
  check(image.ok && image.width == kImageSize && image.height == kImageSize, label + ": TIFF read back at 200 x 200");
  if (!image.ok || image.width != kImageSize || image.height != kImageSize) {
    return;
  }

  const auto radius = silhouetteRadius(image);
  check(radius > kMinimumRadius, label + ": the silhouette reads a radius of " + std::to_string(radius) + " pixels");

  const auto centre = pixelOf(image, kImageSize / 2, kImageSize / 2);
  check(within(centre, expected, kTolerance),
        label + ": the centre pixel reads " + describe(centre) + ", expected " + describe(expected));

  const auto misses = interiorMisses(image, radius, expected);
  check(misses.count == 0, label + ": every pixel within 0.8 of the silhouette radius reads " + describe(expected) +
                               ", " + std::to_string(misses.count) + " do not, the first at (" +
                               std::to_string(misses.column) + ", " + std::to_string(misses.row) + ")");
}

void checkTexture(std::string const& gman, std::string const& ribDir, std::string const& renderer) {
  const auto label = renderer + ", texture";
  check(writeCheckerTexture("checker_texture.tif"), label + ": the checker map is written");
  std::remove("diceweld_texture.tif");
  const auto run = runGman(gman, {"-r", renderer, ribDir + "/diceweld_texture.rib"});
  check(run.exitStatus == 0, label + ": renders");

  const auto image = readGmanTIFF("diceweld_texture.tif");
  check(image.ok && image.width == kImageSize && image.height == kImageSize, label + ": TIFF read back at 200 x 200");
  if (!image.ok || image.width != kImageSize || image.height != kImageSize) {
    return;
  }

  const auto white = Rgba{kAmbient * kFullScale, kAmbient * kFullScale, kAmbient * kFullScale, kFullScale};
  const auto blue = Rgba{0.0, 0.0, kAmbient * kFullScale, kFullScale};
  const auto last = pixelOf(image, kStripColumn, kLastStripRow);
  check(within(last, white, kTextureTolerance), label + ": the last strip reads the texel for s near 1, got " +
                                                    describe(last) + ", expected " + describe(white));
  const auto first = pixelOf(image, kStripColumn, kFirstStripRow);
  check(within(first, blue, kTextureTolerance), label + ": the first strip reads the texel for s near 0, got " +
                                                    describe(first) + ", expected " + describe(blue));
}

} // namespace

int main(int argc, char* argv[]) {
  if (argc < 5) {
    std::fprintf(stderr, "usage: %s <gman-binary> <tests/rib-dir> <renderer> <fixture>...\n", argv[0]);
    return 2;
  }
  const auto gman = std::string(argv[1]);
  const auto ribDir = std::string(argv[2]);
  const auto renderer = std::string(argv[3]);

  for (auto argument = 4; argument < argc; ++argument) {
    const auto name = std::string(argv[argument]);
    if (name == "texture") {
      checkTexture(gman, ribDir, renderer);
      continue;
    }
    checkComposite(gman, ribDir, renderer, name, name == "sphere" ? kTwoLayers : kOneLayer);
  }
  return checkSummary("a welded seam and pole composite exactly once");
}
