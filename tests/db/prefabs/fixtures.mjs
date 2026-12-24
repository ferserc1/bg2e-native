// Independent wire checks for the two reference packages. Run with Node.js.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

function load(name) {
    const file = new URL(`../../../doc/api/db/fixtures/${name}/${name}.bg2prefab`, import.meta.url);
    const doc = JSON.parse(readFileSync(file, 'utf8'));
    assert.equal(doc.fileType, 'bg2e::prefab');
    assert.deepEqual(doc.version, {major: 1, minor: 0, rev: 0});
    assert.equal(doc.scene.length, 1);
    assert.ok(!('mainCamera' in doc) && !('mainPlayer' in doc));
    return doc;
}

const little = new Uint8Array(new Uint32Array([1]).buffer)[0] === 1;
function words(text, type) {
    assert.equal(typeof text, 'string');
    const bytes = Buffer.from(text, 'base64');
    assert.equal(bytes.toString('base64'), text);
    assert.ok(bytes.length > 0 && bytes.length % 4 === 0);
    const {buffer, byteOffset, byteLength} = bytes;
    const view = new DataView(buffer, byteOffset, byteLength);
    const read = type === Float32Array ? 'getFloat32' : 'getUint32';
    const reference = Array.from({length: byteLength / 4}, (_, i) => view[read](i * 4, true));
    if (little && byteOffset % 4 === 0) {
        const direct = new type(buffer, byteOffset, byteLength / 4);
        assert.deepEqual([...direct], reference);
    }
    assert.ok(reference.every(Number.isFinite));
    return reference;
}

function triangle(buffers, secondUV) {
    const keys = ['vertex', 'normal', 'texCoord0', 'index'];
    if (secondUV) keys.push('texCoord1');
    assert.deepEqual(Object.keys(buffers).sort(), keys.sort());
    const vertices = words(buffers.vertex, Float32Array);
    const normals = words(buffers.normal, Float32Array);
    const uv = words(buffers.texCoord0, Float32Array);
    const uv1 = secondUV ? words(buffers.texCoord1, Float32Array) : uv.slice();
    const indices = words(buffers.index, Uint32Array);
    assert.deepEqual(vertices, [0,0,0, 1,0,0, 0,1,0]);
    assert.deepEqual(normals, [0,0,1, 0,0,1, 0,0,1]);
    assert.deepEqual(uv, [0,0, 1,0, 0,1]);
    assert.deepEqual(uv1, uv.map(n => secondUV ? n / 2 : n));
    assert.deepEqual(indices, [0,1,2]);
    // Derive the expected tangent from the two position and UV edges.
    const delta = (a, width, i) => a.slice(width * i, width * (i + 1)).map((x, j) => x - a[j]);
    const [u,v] = delta(uv, 2, 1);
    const [s,t] = delta(uv, 2, 2);
    const edge = delta(vertices, 3, 2);
    const tangent = delta(vertices, 3, 1).map((x, i) => (t * x - v * edge[i]) / (u*t - s*v));
    assert.deepEqual(tangent, [1,0,0]);
}

function apply(matrix, point) {
    assert.equal(matrix.length, 16);
    return point.map((_, row) => point.reduce((sum, v, col) => sum + matrix[4 * col + row] * v, 0));
}

function transform(node) {
    assert.equal(node.type, 'Node');
    assert.ok(!node.components.some(c => c.type === 'Camera'));
    return node.components.find(c => c.type === 'Transform').transformMatrix;
}

const anchor = load('Anchor');
assert.deepEqual(anchor.drawables, {});
assert.deepEqual(apply(transform(anchor.scene[0]), [0,0,0,1]), [3,0,0,1]);
const doc = load('Triangles');
const root = doc.scene[0];
assert.deepEqual(Object.keys(doc.drawables).sort(), ['mesh-1','mesh-2']);
assert.equal(root.children.length, 3);
const ids = new Set([root.id]);
const expected = {
    Owner: ['Drawable', 'mesh-1', [2,2,0,1], 0.4, true],
    Linked: ['DrawableInstance', 'mesh-1', [5,1,0,1], 0.2, true],
    Ownerless: ['DrawableInstance', 'mesh-2', [8,1,0,1], 0.9, false]
};
for (const [id, resource] of Object.entries(doc.drawables)) {
    assert.equal(resource.submeshes.length, 1);
    assert.equal(resource.submeshes[0].material.roughness, 0.9);
    triangle(resource.submeshes[0].buffers, id === 'mesh-2');
}
for (const node of root.children) {
    assert.ok(node.id && !ids.has(node.id));
    ids.add(node.id);
    const placement = node.components.find(c => c.drawableId);
    assert.ok(!('path' in placement));
    const resource = doc.drawables[placement.drawableId];
    const original = resource.submeshes[0];
    const part = placement.submeshes[0];
    assert.ok(!('buffers' in part));
    const material = {...original.material, ...part.material};
    for (const key of ['albedoTexture','roughnessTexture','metalnessTexture','normalTexture',
                       'ambientOcclussion','lightEmissionTexture']) assert.equal(material[key], null);
    const origin = [0,0,0,1];
    const point = placement.type === 'DrawableInstance' && part.transform
        ? apply(part.transform, origin)
        : apply(placement.transform ?? resource.transform, apply(part.transform ?? original.transform, origin));
    const world = apply(transform(root), apply(transform(node), point));
    assert.deepEqual([placement.type, placement.drawableId, world, material.roughness,
        placement.rayTracingEnabled], expected[node.name]);
    delete expected[node.name];
}
assert.deepEqual(expected, {});
console.log('Anchor and Triangles passed: 9 buffers, 3 placements, matrices, materials and tracing.');
