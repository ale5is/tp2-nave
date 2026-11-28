#version 100

precision mediump float;

uniform sampler2D u_guest_texture;
uniform vec4 u_texture_params;
uniform vec4 u_fog_color;
uniform float u_fog_enabled;
uniform float u_uv_rect_enabled;

varying mediump vec2 v_texcoord;
varying lowp vec4 v_color;
varying mediump float v_fog;
varying mediump vec4 v_uv_rect;

void main() {
    vec4 color = v_color;

    if (u_texture_params.x > 0.5) {
        vec2 uv = v_texcoord;
        if (u_uv_rect_enabled > 0.5) {
            uv = clamp(uv, v_uv_rect.xy, v_uv_rect.zw);
        }

        vec4 texel = texture2D(u_guest_texture, uv);
        float function = floor(u_texture_params.y + 0.5);

        if (function < 0.5) {
            color *= texel;
        } else if (function < 1.5) {
            color = vec4(mix(color.rgb, texel.rgb, texel.a), color.a);
        } else if (function < 2.5) {
            color = vec4(mix(color.rgb, texel.rgb, texel.rgb), color.a * texel.a);
        } else {
            color = texel;
        }
    }

    if (u_fog_enabled > 0.5) {
        color.rgb = mix(u_fog_color.rgb, color.rgb, clamp(v_fog, 0.0, 1.0));
    }

    float alpha_function = floor(u_texture_params.w + 0.5);
    float reference = u_texture_params.z / 255.0;
    float alpha = color.a;
    bool passed = true;

    if (alpha_function > 0.5 && alpha_function < 1.5) passed = false;
    else if (alpha_function > 1.5 && alpha_function < 2.5) passed = abs(alpha - reference) < 0.002;
    else if (alpha_function > 2.5 && alpha_function < 3.5) passed = abs(alpha - reference) >= 0.002;
    else if (alpha_function > 3.5 && alpha_function < 4.5) passed = alpha < reference;
    else if (alpha_function > 4.5 && alpha_function < 5.5) passed = alpha <= reference;
    else if (alpha_function > 5.5 && alpha_function < 6.5) passed = alpha > reference;
    else if (alpha_function > 6.5 && alpha_function < 7.5) passed = alpha >= reference;

    if (!passed) discard;
    gl_FragColor = color;
}
