这里的 .matdef 文件定义可共享的运行时 Material。根定义声明 techniques.default、属性和纹理槽。
techniques.default.shaders 中的 vs 和 fs 各自提供 path 和 entry，例如 "vs": { "path": "HLSL/ScreenQuad_v.hlsl", "entry": "VSMain" }。
一对一配对的顶点和像素阶段共用一个文件，例如 HLSL/IMGUI.hlsl，入口分别为 VSMain 和 PSMain。与多个阶段搭配的着色器保留独立的 _v.hlsl 和 _f.hlsl 文件。
派生定义可以只替换其中一个阶段，另一个继承父定义。
派生定义通过 base 引用另一份 .matdef，未填写的字段沿用父定义。attributes 按名称覆盖参数，maps 按槽名覆盖贴图。
模型用有序的 .matList（MaterialList 数组）分配材质槽。数组元素可以只写 base，也可以使用与独立派生定义相同的覆盖写法。./ 开头的贴图路径相对于声明它的文件。
同一槽的默认材质可以被多个模型对象共享。单独修改一个模型时，显式调用 Model::getOrCreateMaterialInstance(slot)。
