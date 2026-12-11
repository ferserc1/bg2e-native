/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <bg2e/common.hpp>

#include <bg2e/geo/Mesh.hpp>

namespace bg2e {
namespace geo {

// The torus lies in the XZ plane around the Y axis. majorRadius is the distance
// from the center of the torus to the center of the tube, minorRadius is the
// radius of the tube itself. A single submesh named "surface" is emitted.
extern BG2E_API bg2e::geo::MeshP* createTorusP(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPC* createTorusPC(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPN* createTorusPN(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPU* createTorusPU(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPNU* createTorusPNU(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPNC* createTorusPNC(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPNUC* createTorusPNUC(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPNUT* createTorusPNUT(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);
extern BG2E_API bg2e::geo::MeshPNUUT* createTorusPNUUT(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);

// Default torus type is PNUUT
extern BG2E_API bg2e::geo::MeshPNUUT* createTorus(float majorRadius, float minorRadius, uint32_t majorSegments, uint32_t minorSegments, bool invertFaces = false);

}
}
