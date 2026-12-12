# Geometry builder architecture

The builder converts an ordered recipe into a drawable, a collider or both. The confirmed scene retains both the authored recipe and the baked output. In Composer, Volume edits a private copy until Apply or a successful Save.

| Layer | Responsibility |
| --- | --- |
| `bg2e::geobuild` | Validate recipes, evaluate solid booleans through the private Manifold adapter, derive logical surfaces, track assignments and bake vertices. The CPU API also provides snapshot-based picking and anchored dimensions. |
| `bg2e::scene::GeometryBuilderComponent` | Store confirmed authored data and coordinate publication of generated components, including graphics retirement for visual changes. |
| `bg2e::draw` and `bg2e::db` | Render, stage scene save and export ordinary BG2 geometry and packaged textures. Instances share geometry while retaining independent appearance. |
| Composer's `workspaces::volume` | Own draft history, revision-scoped viewport interactions, object occlusion, selection and pastel previews. `AppDelegate` coordinates session and document state. |

## Output ownership

[GeometryBuilderComponent](../api/scene/GeometryBuilderComponent.md) tracks each generated output separately. The evaluated surface supplies immutable local points and triangles for a collision output. Regrouping materials can reuse that surface. The [scene codec](../api/db/DrawableSceneFormat.md#geometry-builder) persists it inline, so a collider-only publication needs no model file. The solver builds a static mesh or convex hull during [preview preparation](physics.md#scheduling). A drawable uses the existing resource path. Empty results remove generated outputs while retaining the recipe and manual components.

## Build a wall and assign its fronts

The following example builds a six-unit-wide wall. A through-cut separates the two front surfaces, so they can be selected independently and still share one finish. Pass the node's world matrix when baking a placed wall.

```cpp
#include <bg2e/geobuild/DrawableAssembly.hpp>
#include <bg2e/geobuild/Evaluation.hpp>
#include <bg2e/geobuild/Regions.hpp>

#include <stdexcept>
#include <vector>

bg2e::geobuild::DrawableAssembly buildWall(const glm::mat4& ownerToWorld)
{
    using namespace bg2e::geobuild;

    Recipe recipe;
    Primitive wall{.label = "Wall"};
    wall.localTransform = glm::scale(glm::mat4(1), glm::vec3(6, 3, 0.3f));
    const auto wallId = recipe.add(wall);

    Primitive opening{.label = "Full-height opening"};
    opening.localTransform = glm::scale(glm::mat4(1), glm::vec3(1, 4, 1));
    if (!wallId || !recipe.add(opening, BooleanOperation::Subtract))
    {
        throw std::runtime_error("Invalid wall recipe");
    }

    const auto evaluated = evaluate(recipe);
    if (const auto* error = std::get_if<EvaluationError>(&evaluated))
    {
        throw std::runtime_error(error->message);
    }

    const auto regions = extractLogicalRegions(
        std::get<std::shared_ptr<const EvaluatedGeometry>>(evaluated));
    SurfaceGroups groups(regions);
    std::vector<RegionId> fronts;
    for (RegionId region = 0; region < regions->regions.size(); ++region)
    {
        const auto source = regions->regions[region].source;
        if (source.operandId == *wallId && source.patch == SourcePatch::PositiveZ)
        {
            fronts.push_back(region);
        }
    }

    const auto brick = groups.createGroup("Brick");
    if (fronts.size() != 2 || !brick || !groups.assign(*regions, fronts, brick))
    {
        throw std::runtime_error("Expected two independently selectable fronts");
    }
    const auto surface = bakeSurfaceVertices(regions, ownerToWorld);
    return assembleDrawable(surface, groups);
}
```

This function returns a prepared CPU drawable for a geometry-only consumer. For an editable scene, keep `recipe`, `surface` and `groups` and call `builder.publish(recipe, surface, groups, engine)` on the attached [GeometryBuilderComponent](../api/scene/GeometryBuilderComponent.md) at the stopped graphics boundary. Publication performs the assembly and updates the authored definition only after the output is ready.

For example, at the graphics update boundary an attached builder can
publish already prepared data and report the diagnostic to the caller.

```cpp
#include <bg2e/geobuild/SurfaceVertices.hpp>
#include <bg2e/scene/GeometryBuilderComponent.hpp>

bg2e::draw::DrawableCacheDiagnostic publishWall(
    bg2e::scene::GeometryBuilderComponent& builder, const bg2e::geobuild::Recipe& recipe,
    const bg2e::geobuild::SurfaceVertices& surface, const bg2e::geobuild::SurfaceGroups& groups,
    bg2e::draw::Engine& engine)
{
    return builder.publish(recipe, surface, groups, engine);
}
```

Use the resulting ordinary scene owner with the
[complete scene writer](../api/db/DrawResourceIO.md). A model-only export
uses `bg2e::db::exportDrawableModelBg2` and writes the baked drawable and
its texture dependencies.

## Resize from an opposite anchor

Given an existing recipe, a cutter ID and its builder-to-world matrix, capture the +X side and enter an exact width. Use `drag(outwardWorldDisplacement)` instead for pointer samples, from the same gesture baseline on every move.

```cpp
#include <bg2e/geobuild/PrimitiveDimensions.hpp>

bool setCutterWidth(bg2e::geobuild::Recipe& recipe, bg2e::geobuild::PrimitiveId cutter,
    const glm::dmat4& builderToWorld, double width)
{
    using namespace bg2e::geobuild;
    const auto* operand = recipe.find(cutter);
    if (!operand)
    {
        return false;
    }

    auto primitive = operand->primitive;
    const auto gesture = DimensionGesture::begin(primitive, DimensionHandle::PositiveX, builderToWorld, {});
    const auto matrix = gesture ? gesture->setExtent(width) : std::nullopt;
    if (!matrix)
    {
        return false;
    }
    primitive.localTransform = *matrix;
    return recipe.replace(cutter, primitive);
}
```

## From topology to a portable scene

Connected triangles from one source patch define a logical region. A full-height opening can split the front into two regions; an ordinary window can leave one connected front around the opening. UV seams on curved surfaces duplicate render vertices without fragmenting the logical region. Assignment references retained with the recipe can be rematched on regeneration. Unmatched faces use the default material.

Baked vertices stay owner-local. World-space UV projection places separate coplanar walls on the same texture grid at evaluation time. Moving a published drawable carries its UVs with it. Geometric regeneration reprojects in the current world frame, and material reassignment can reuse both baked UV channels. An isolated BG2 keeps the owner-local pivot and carries normal material and texture references.

Composer never adds the draft overlays and operand gizmos to the authored graph. Its geometry tool can cycle hits on overlapping operands, including cutters. **Surface Materials** picks the nearest visible region in the current evaluated revision and uses transient fills and outlines. Material slots are authored through the selection; actual material attributes are edited on the published drawable in Scene.

Apply evaluates and publishes the draft, then returns to Scene. Save and Save As use the staged scene writer and establish a fresh cancel and undo baseline after a successful write. A failed changed-draft save restores the previous recipe, generated outputs and instance appearance and retains the draft. The baked drawable remains usable in a consumer that skips an unregistered builder component. The [industrial interoperability probe](../../tests/geobuild/interoperability/README.md) exercises that path with native C++ and the TypeScript reader.

See the [SDK reference](../api/geobuild/index.md), [workspace architecture](workspaces.md) and [Composer workflow](../apps/composer/volume.md).
