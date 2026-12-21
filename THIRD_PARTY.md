# Third-party material

Prisma's own source, documentation and renders are licensed under
[Apache 2.0](LICENSE). The files below are redistributed in this repository
under their own terms.

## Assets

| File | Author | License |
| :--- | :--- | :--- |
| [`benchmarks/espresso/photo/studio.hdr`](benchmarks/espresso/photo/studio.hdr), unmodified [Brown Photostudio 02](https://polyhaven.com/a/brown_photostudio_02) | Sergej Majboroda, Poly Haven | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |

The test models in [`tests/fixtures/gltf/`](tests/fixtures/gltf/SOURCES.md) are
unmodified copies from the
[Khronos glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets):

| Model | Author | License |
| :--- | :--- | :--- |
| Box, BoxAnimated, BoxTextured, RiggedSimple | © 2017 Cesium | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| EmissiveStrengthTest | Ed Mackey, © 2022 AGI | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| SimpleSparseAccessor | Marco Hutter, 2017 | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| SimpleMorph | Marco Hutter, 2017 | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| InterpolationTest | Khronos, 2017 | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| CompareClearcoat, CompareIor, CompareIridescence | Eric Chadwick and DGG, 2024 | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |

BoxTextured shows the Cesium logo and the Compare models show the glTF logo.
Those marks belong to Cesium and the Khronos Group. No license here covers them.

## Optional tools, not included

Some examples and tests install packages such as Three.js, esbuild, `webgpu`,
Manifold and NumPy. They are downloaded from their own registries under their
own licenses. The core headers and Studio do not require them. The generated
Berry POP and Espresso viewers embed Three.js and keep its MIT license notice.

## Adding material

List every new third-party file here with its source, author and license, in
the same pull request. Do not copy GPL code into Prisma.
