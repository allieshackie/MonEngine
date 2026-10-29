#version 460

out vec2 vTexCoord;

void main() {
    float x = -1.0 + float((gl_VertexID & 1) << 2);
    float y = -1.0 + float((gl_VertexID & 2) << 1);
    
    vTexCoord.x = x * 0.5 + 0.5;
    // Offscreen render targets have the opposite texture Y origin to the swapchain.
    vTexCoord.y = 1.0 - (y * 0.5 + 0.5);
    
    gl_Position = vec4(x, y, 0.0, 1.0);
}
