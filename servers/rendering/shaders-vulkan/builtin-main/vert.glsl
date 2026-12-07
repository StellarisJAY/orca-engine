#version 450

// 延迟渲染的 main pass：只用一个覆盖整个屏幕的三角形。
//
// 顶点完全由 gl_VertexIndex 生成，不需要顶点缓冲，因此 main 管线不声明任何
// 顶点输入（draw 时调用 pass_draw(pass, 3, 1, 0)）
// 三角形取 (-1,-1)、(3,-1)、(-1,3) 三个顶点：它的包围盒完整覆盖 NDC

void main()
{
    // 0 -> (-1, -1)，1 -> (3, -1)，2 -> (-1, 3)
    vec2 position = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
}
