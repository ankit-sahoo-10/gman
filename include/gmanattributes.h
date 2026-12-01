/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*----------------------------------------------------------
  Copyright (C) Lionel Joseph Lacour 2000, 2001
  2000/08/06 First release
  ----------------------------------------------------------
  RenderMan graphic state attributes.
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

#pragma once

#include <memory>
#include <string>

#include "gman/export.h"
#include "gmanbasis.h"
#include "gmanbbox.h"
#include "gmancolor.h"
#include "gmandisplacementshader.h"
#include "gmanlightsourcemgr.h"
#include "gmanloadableshader.h"
#include "gmanparameterlist.h"
#include "gmansurfaceshader.h"
#include "gmantrimcurve.h"
#include "gmanvolumeshader.h"
#include "ri.h"

struct GMANTextureCoordinates {
  RtFloat s1, t1, s2, t2;
  RtFloat s3, t3, s4, t4;
};

struct GMANDetailRange {
  RtFloat minVisible;
  RtFloat lowerTransition;
  RtFloat upperTransition;
  RtFloat maxVisible;
};

struct GMANGeometricApproximation {
  RtToken type;
  RtFloat value;
};

class GMAN_EXPORT GMANAttributes {
private:
  /* SHADING ATTRIBUTES */
  RtColor color;
  RtColor opacity;

  GMANTextureCoordinates textureCoordinates;
  GMANLightList lightList;

  // The handle RiAreaLightSourceV most recently registered on this frame,
  // 0 when none is pending. A plain RtLightHandle, not a shader module:
  // "arealight" is a built-in name RiAreaLightSourceV matches directly,
  // carrying no loadable shader of its own. Living here gives it RISpec's
  // "up to the next AttributeEnd" scoping for free, through the same
  // attribute-stack copy on AttributeBegin and pop on AttributeEnd every
  // other member here relies on.
  RtLightHandle pendingAreaLight = 0;

  // Shared, not deep-copied: a loaded module is immutable once dlopen'd, and
  // AttributeBegin/AttributeEnd (GMANGraphicState::attributesStack.push
  // (attributesStack.top())) copies GMANAttributes on every block entry --
  // deep-copying would re-dlopen on every block even when no shader
  // changes inside it. A shared_ptr also makes the block's own semantics
  // free: reassigning a block-local shared_ptr (RiSurface inside
  // AttributeBegin) leaves the parent's copy untouched, and AttributeEnd
  // discards it along with the rest of the popped GMANAttributes.
  std::shared_ptr<GMANLoadableShader> surfaceModule;
  std::shared_ptr<GMANSurfaceShader const> surface;

  std::shared_ptr<GMANLoadableShader> atmosphereModule;
  GMANVolumeShader* atmosphere;

  std::shared_ptr<GMANLoadableShader> interiorModule;
  GMANVolumeShader* interior;

  std::shared_ptr<GMANLoadableShader> exteriorModule;
  GMANVolumeShader* exterior;

  std::shared_ptr<GMANLoadableShader> displacementModule;
  GMANDisplacementShader* displacement;

  RtFloat shadingRate;
  RtToken shadingInterpolation;
  bool matte;

  /* GEOMETRY ATTRIBUTES */
  GMANBBox bound;
  GMANBBox detail;
  GMANDetailRange detailRange;
  GMANGeometricApproximation geometricApproximation;
  RtToken orientation;
  RtInt sides;
  GMANTrimCurve trimCurves;
  GMANBasis uvBasis;
  GMANBasis objectBasis;
  bool objectFlag;

public:
  GMANAttributes();
  ~GMANAttributes();

  /* SHADING ATTRIBUTES */
  RtVoid setColor(RtColor c);
  RtVoid setOpacity(RtColor o);
  GMANColor getColor() const { return GMANColor(color[0], color[1], color[2]); };
  GMANColor getOpacity() const { return GMANColor(opacity[0], opacity[1], opacity[2]); };

  RtVoid setTextureCoordinates(RtFloat s1, RtFloat t1, RtFloat s2, RtFloat t2, RtFloat s3, RtFloat t3, RtFloat s4,
                               RtFloat t4);
  GMANTextureCoordinates const getTextureCoordinates() const { return textureCoordinates; };

  // RiLightSource
  RtVoid setIlluminate(RtLightHandle lh, RtBoolean onoff);
  const GMANLightList& getLightList() const { return lightList; };

  // RiAreaLightSource
  RtVoid setAreaLight(RtLightHandle lh) { pendingAreaLight = lh; }
  RtLightHandle getAreaLight() const { return pendingAreaLight; }

  /* SHADERS */
  RtVoid setSurface(std::string const& name, GMANParameterList const& pl);
  std::shared_ptr<GMANSurfaceShader const> getSurface(RtFloat /*time*/) const { return surface; };

  RtVoid setAtmosphere(std::string const& name, GMANParameterList const& pl);
  const GMANVolumeShader* getAtmosphere(RtFloat /*time*/) const { return atmosphere; };

  RtVoid setInterior(std::string const& name, GMANParameterList const& pl);
  const GMANVolumeShader* getInterior(RtFloat /*time*/) const { return interior; };

  RtVoid setExterior(std::string const& name, GMANParameterList const& pl);
  const GMANVolumeShader* getExterior(RtFloat /*time*/) const { return exterior; };

  RtVoid setDisplacement(std::string const& name, GMANParameterList const& pl);
  const GMANDisplacementShader* getDisplacement(RtFloat /*time*/) const { return displacement; };

  RtVoid setShadingRate(RtFloat sz);
  RtFloat getShadingRate() const { return shadingRate; };

  RtVoid setShadingInterpolation(RtToken si);
  RtToken getShadingInterpolation() const { return shadingInterpolation; };

  RtVoid setMatte(RtBoolean on);
  bool getMatte() const { return matte; };

  /* GEOMETRY ATTRIBUTES */
  RtVoid setBound(RtBound b);
  GMANBBox const getBound(RtFloat /*time*/) const { return bound; };

  RtVoid setDetail(RtBound d);
  GMANBBox const getDetail(RtFloat /*time*/) const { return detail; };

  RtVoid setDetailRange(RtFloat minv, RtFloat lt, RtFloat up, RtFloat maxv);
  GMANDetailRange const getDetailRange() const { return detailRange; };

  RtVoid setGeometricApproximation(RtToken ga, RtFloat v);
  GMANGeometricApproximation const getGeometricApproximation() const { return geometricApproximation; };

  RtVoid setOrientation(RtToken o);
  RtToken getOrientation() const { return orientation; };

  RtVoid toggleOrientation();

  RtVoid setSides(RtInt n);
  RtInt getSides() const { return sides; };

  RtVoid setTrimCurves(GMANTrimCurve const& tc);
  GMANTrimCurve const getTrimCurves() const { return trimCurves; };

  RtVoid setUVBasis(RtBasis u, RtInt ustep, RtBasis v, RtInt vstep);

  RtVoid setObjectBasis(GMANBasis* b);
  RtVoid clearObjectFlag();
  GMANBasis const getUVBasis() const {
    if (objectFlag == true)
      return objectBasis;
    else
      return uvBasis;
  };
};

namespace gman {

// A parametric surface's four corner texture coordinates in the order (0,0),
// (1,0), (0,1), (1,1): attr's RiTextureCoordinates corners, overridden by pl's
// "st" (eight floats), then by its "s" and "t" (four floats each, each
// overriding only its own component).
GMAN_EXPORT GMANTextureCoordinates resolveParametricCorners(GMANParameterList const& pl, GMANAttributes const& attr);

} // namespace gman
