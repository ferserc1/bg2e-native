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

#include <bg2e/scene/UIInteractionComponent.hpp>
#include <bg2e/scene/CharacterControllerComponent.hpp>
#include <bg2e/scene/PlayerControllerComponent.hpp>
#include <bg2e/scene/FirstPersonControllerComponent.hpp>
#include <bg2e/scene/CameraComponent.hpp>
#include <bg2e/scene/Chain.hpp>
#include <bg2e/scene/ChainJoint.hpp>
#include <bg2e/scene/Component.hpp>
#include <bg2e/scene/ComponentEditing.hpp>
#include <bg2e/scene/ComponentIssues.hpp>
#include <bg2e/scene/ComponentFactoryRegistry.hpp>
#include <bg2e/scene/DrawableRenderComponent.hpp>
#include <bg2e/scene/DrawableComponent.hpp>
#include <bg2e/scene/DrawableInstanceComponent.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>
#include <bg2e/scene/drawable_resources.hpp>
#include <bg2e/scene/DrawableRegistry.hpp>
#include <bg2e/scene/BoundingBox.hpp>
#include <bg2e/scene/EnvironmentComponent.hpp>
#include <bg2e/scene/FindCameraVisitor.hpp>
#include <bg2e/scene/FindNodeComponentVisitor.hpp>
#include <bg2e/scene/FindNodeVisitor.hpp>
#include <bg2e/scene/FindNodeByProperties.hpp>
#include <bg2e/scene/InputVisitor.hpp>
#include <bg2e/scene/LightComponent.hpp>
#include <bg2e/scene/TextFontComponent.hpp>
#include <bg2e/scene/PrimitiveDrawableComponent.hpp>
#include <bg2e/scene/TextComponent.hpp>
#include <bg2e/scene/UserInterfaceComponent.hpp>
#include <bg2e/scene/NodeVisitor.hpp>
#include <bg2e/scene/OrbitCameraComponent.hpp>
#include <bg2e/scene/PhysicsDomainComponent.hpp>
#include <bg2e/scene/ColliderComponent.hpp>
#include <bg2e/scene/TriggerBaseComponent.hpp>
#include <bg2e/scene/TriggerComponent.hpp>
#include <bg2e/scene/RigidBodyComponent.hpp>
#include <bg2e/scene/FixedScaleTransformController.hpp>
#include <bg2e/scene/PolarTransformController.hpp>
#include <bg2e/scene/ResizeViewportVisitor.hpp>
#include <bg2e/scene/Scene.hpp>
#include <bg2e/scene/TransformComponent.hpp>
#include <bg2e/scene/TransformVisitor.hpp>
#include <bg2e/scene/UpdateVisitor.hpp>
#include <bg2e/scene/Node.hpp>

#include <bg2e/scene/EnvironmentCaptureComponent.hpp>
