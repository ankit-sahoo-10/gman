/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Copyright (c) 2026 Ankit Sahoo <fkinggenie@gmail.com>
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
 * GMANAttributes keeps the Bound and Detail boxes apart: each getter
 * returns the box its own setter stored.
 */

#include <string>

#include "check.h"
#include "gmanattributes.h"
#include "gmanbbox.h"
#include "gmanpoint.h"

namespace {

bool samePoint(GMANPoint const& a, GMANPoint const& b) {
  return a.getX() == b.getX() && a.getY() == b.getY() && a.getZ() == b.getZ();
}

bool sameBox(GMANBBox const& box, RtBound const expected) {
  return samePoint(box.getMin(), GMANPoint(expected[0], expected[2], expected[4])) &&
         samePoint(box.getMax(), GMANPoint(expected[1], expected[3], expected[5]));
}

void testEachGetterReturnsItsOwnBox() {
  auto attributes = GMANAttributes();
  RtBound bound = {-1.0, 1.0, -2.0, 2.0, -3.0, 3.0};
  RtBound detail = {10.0, 11.0, 20.0, 22.0, 30.0, 33.0};
  attributes.setBound(bound);
  attributes.setDetail(detail);

  check(sameBox(attributes.getBound(0.0), bound), "getBound returns the box setBound stored");
  check(sameBox(attributes.getDetail(0.0), detail), "getDetail returns the box setDetail stored");
}

} // namespace

int main() {
  testEachGetterReturnsItsOwnBox();
  return checkSummary("attributes detail tests passed");
}
