#version 100

precision highp float;

attribute vec4 a_position;
attribute vec2 a_texcoord;
attribute vec4 a_color;
attribute vec4 a_uv_rect;

uniform mat4 u_transform;
uniform vec4 u_viewport;
uniform vec4 u_uv_transform;
uniform vec4 u_view_z;
uniform vec2 u_fog_params;

varying mediump vec2 v_texcoord;
varying lowp vec4 v_color;
varying mediump float v_fog;
varying mediump vec4 v_uv_rect;

void main() {
    v_texcoord = a_texcoord * u_uv_transform.xy + u_uv_transform.zw;
    v_color = a_color;
    v_uv_rect = a_uv_rect;

    if (u_viewport.z > 0.5) {
        vec2 ndc = (a_position.xy / u_viewport.xy) * 2.0 - 1.0;
        gl_Position = vec4(ndc, clamp(a_position.z / 65535.0, 0.0, 1.0) * 2.0 - 1.0, 1.0);
        v_fog = 1.0;
    } else {
        vec4 clip = u_transform * vec4(a_position.xyz, 1.0);
        gl_Position = clip;
        float view_depth = dot(u_view_z, vec4(a_position.xyz, 1.0));
        v_fog = (view_depth + u_fog_params.x) * u_fog_params.y;
    }
}
