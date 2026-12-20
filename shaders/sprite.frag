#version 450

// SDL_GPU SPIR-V rules: fragment samplers live in set 2.
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;

layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D sprite_texture;

void main()
{
    out_color = texture(sprite_texture, v_uv) * v_color;
}
