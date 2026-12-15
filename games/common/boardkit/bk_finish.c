/* Table photography. Operate in linear light, after ambient occlusion and before
 * focus, bloom and the display curve. Cards, counters and custom game models can
 * share this lighting even when they use different material shaders. */
#include "bk_finish.h"
#include "cartwheel/gpu.h"
#include "cartwheel/debug.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include <string.h>
#include <math.h>

/* The two backends expose different depth buffers. Convert both to positive
 * camera distance. The second difference cancels the slope of the tabletop.
 * A sharp step away from the lens catches a strip of the window on the lip,
 * and shades the adjacent recess. Bound its width in pixels to retain print. */
#define SOURCE(...) #__VA_ARGS__ "\n"
/* In the horizontal surface's own coordinates. A negative strength selects
 * woven cloth. The warp of the growth rings changes from plank to plank. */
#define FIBRES(F) SOURCE( \
  F board = floor(p.y*0.82); \
  F x = p.x+board*13.4; \
  F y = p.y+board*5.7; \
  F wave = sin(x*0.56+sin(y*3.1))*0.75+sin(0.23*x+2.0*y)*2.2; \
  F rings = y*43.0+wave+0.28*sin(x*2.1+5.0*y); \
  F dark = max(0.0,sin(rings)); \
  F late = dark*dark*dark*dark; \
  F grain = 0.035-0.175*late+0.064*sin(rings*0.39)+0.048*sin(rings*2.19+x*0.78); \
  F thread = sin(p.x*103.0)*sin(p.y*99.0); \
  F fleck = fract(52.982*fract(dot(floor(p*119.0),vec2f(0.06711,0.00584))))-0.5; \
  F cloth = 0.077*thread+0.205*fleck+0.03*sin(5.0*p.y+sin(p.x*4.0)); \
  return mix(cloth,grain+0.085*fleck,step(0.0,strength)); \
)
/* Approximate the window as a patch above the far left of the table.
 * Compare the height of each blocker to the rising light ray. Projecting
 * onto world up removes the slope of the board even at low camera angles.
 * Successively wider taps give the penumbra a softer outer edge. */
#define CONTACT(F) SOURCE( \
  F other = distance_at(uv+delta*px); \
  F rise = (z-other)*slope.x+dot(delta,slope.yz)*min(other/z,1.0); \
  F reach = length(delta); \
  return smoothstep(0.14+0.23*reach,0.48+1.05*reach,rise)*(1.0-smoothstep(65.0,140.0,rise)); \
)
/* Recover the tangent plane from the nearer slope on each axis, so a
 * foreground silhouette does not smear a highlight across the board.
 * A satin finish reflects a large window, an overhead strip and a narrow
 * rim light. Only the broad, weak reflection reaches horizontal print. */
#define SATIN(F,V2,V3,RGB) SOURCE( \
  V2 steep = vec2f(right+left,up+down); \
  V2 slopes = mix(vec2f(right,up),-vec2f(left,down),step(abs(vec2f(left,down)),abs(vec2f(right,up)))); \
  V2 gradient = mix(0.5*vec2f(right-left,up-down),slopes,smoothstep(vec2f(0.06),vec2f(0.65),abs(steep))); \
  V2 ray = (uv-vec2f(0.5))*pixel.z/pixel.xy; \
  V3 normal = normalize(RGB(gradient,1.0+dot(gradient,ray))); \
  V3 eye = normalize(RGB(-ray,1.0)); \
  F face = clamp(dot(normal,eye),0.0,1.0); \
  F wall = 1.0-smoothstep(0.95,0.999,dot(normal,camera_up.xyz)); \
  V3 mirror = reflect(-eye,normal); \
  F angle = pow(1.0-face,4.0); \
  F broad = max(dot(mirror,RGB(-0.57,0.64,0.515)),0.0); \
  F panel = abs(dot(mirror,RGB(0.67,0.0,0.742))); \
  F pane = smoothstep(0.80,0.94,broad)*(1.0-smoothstep(0.04,0.21,panel)); \
  F strip = smoothstep(0.52,0.81,mirror.x)*(1.0-smoothstep(0.02,0.19,abs(mirror.z+0.27))); \
  F rim = smoothstep(0.82,0.98,mirror.y); \
  F relief = wall*(1.0-smoothstep(0.9,2.0,length(gradient))*0.2); \
  V3 spec = (RGB(1.0,0.953,0.86)*(0.15*pow(broad,7.0)+0.32*pane)+RGB(0.71,0.84,1.0)*(0.22*strip+0.16*rim))*(0.4+angle)*relief; \
  F falloff = 1.0-0.14*wall*(1.0-clamp(dot(normal,RGB(-0.66,0.7,0.21)),0.0,1.0)); \
)
/* Finer than the painted grain. The two spatial bands fade independently
 * beyond their sampling limit. Stable coordinates keep still frames still. */
#define TOOTH(F,V2,V3,RGB) SOURCE( \
  V3 pos = point*pixel.w; \
  V2 fibre = vec2f(pos.x+pos.y*0.41,pos.z+pos.y*0.83); \
  F sample_size = world_pixel*pixel.w/max(0.18,face); \
  F rough = fract(52.982*fract(dot(floor(fibre*223.0),vec2f(0.06711,0.00584))))-0.5; \
  F speck = fract(52.982*fract(dot(floor(fibre*542.0),vec2f(0.00584,0.06711))))-0.5; \
  F fibre_lit = cos(fibre.y*310.0+sin(fibre.x*17.0+fibre.y*3.7)+rough)*0.026; \
  F tooth = (rough*0.14+fibre_lit)*(1.0-smoothstep(0.002,0.008,sample_size))+speck*0.105*(1.0-smoothstep(0.0008,0.003,sample_size)); \
)
#define LIGHTING(F,V2,V3,V4,RGB) SOURCE( \
  V2 dx = pixel.xy * vec2f(1.0,0.0); \
  V2 dy = pixel.xy * vec2f(0.0,1.0); \
  F z = distance_at(uv); \
  F world_pixel = max(0.000001,z*pixel.z); \
  F left = (distance_at(uv-dx)-z)/world_pixel; \
  F right = (distance_at(uv+dx)-z)/world_pixel; \
  F up = (distance_at(uv+dy)-z)/world_pixel; \
  F down = (distance_at(uv-dy)-z)/world_pixel; \
  V2 inc = camera_up.xy; \
  F toward = camera_up.z-dot((uv-vec2f(0.5))*2.0,inc*camera_up.ww*vec2f(pixel.x/pixel.y,1.0)); \
  V3 slope = RGB(toward/world_pixel,inc); \
  F r = max(0.8,0.00165/pixel.y); \
  F close_shade = contact(uv,pixel.xy,z,slope,vec2f(-1.0,0.0))+contact(uv,pixel.xy,z,slope,vec2f(0.0,1.0)); \
  F near_shade = contact(uv,pixel.xy,z,slope,r*vec2f(-1.3,0.3))+contact(uv,pixel.xy,z,slope,r*vec2f(-0.55,1.5))+contact(uv,pixel.xy,z,slope,r*vec2f(-1.8,1.35)); \
  F far_shade = contact(uv,pixel.xy,z,slope,r*vec2f(-2.8,0.5))+contact(uv,pixel.xy,z,slope,r*vec2f(-1.1,3.1))+contact(uv,pixel.xy,z,slope,r*vec2f(-3.4,2.5)); \
  F outer = contact(uv,pixel.xy,z,slope,r*vec2f(-4.6,2.1))+contact(uv,pixel.xy,z,slope,r*vec2f(-3.1,4.9))+contact(uv,pixel.xy,z,slope,r*vec2f(-6.2,4.8)); \
  F shade = 1.0-0.14*close_shade-0.095*near_shade-0.058*far_shade-0.033*outer; \
  F lip = smoothstep(0.35,2.8,max(left+right,up+down)); \
  F crease = smoothstep(0.45,3.5,max(-left-right,-up-down)); \
  F key = smoothstep(-0.4,1.3,max(left,up)-max(right,down)); \
  V2 q = uv-vec2f(0.43,0.56); \
  F window = exp(-5.0*dot(q,q)); \
  F fill = smoothstep(0.05,0.94,uv.x+0.22*(1.0-uv.y)); \
  V3 balance = mix(RGB(1.07,1.025,0.958),RGB(0.94,0.99,1.095),fill); \
  V3 light = balance*(0.80+0.42*window)*(1.0-0.33*crease); \
  F luma = dot(src.rgb,RGB(0.2126,0.7152,0.0722)); \
  F reflection = lip*(0.012+0.072*key)*(0.60+0.40*window); \
  V3 glint = mix(RGB(0.67,0.76,0.95),RGB(1.0,0.91,0.74),key)*reflection; \
  F clip_z = (projection_z.y-z*projection_z.x)/(projection_z.w-z*projection_z.z); \
  V4 wp = inverse_vp*vec4f(uv*2.0-vec2f(1.0),clip_z,1.0); \
  V3 point = wp.xyz/wp.w; \
  F plane = 1.0-smoothstep(0.002,0.006,abs((point.y-surface.x)*surface.y)); \
  V2 st = mix(point.zx,point.xz,step(0.0,surface.y))*abs(surface.y); \
  F grain = fibres(st,surface.z); \
  F finish = 1.0+plane*abs(surface.z)*grain; \
  V2 offset = st-vec2f(-3.3,-3.5); \
  F shine = exp(-0.037*dot(offset,offset))*surface.w*plane; \
) SATIN(F,V2,V3,RGB) TOOTH(F,V2,V3,RGB) SOURCE( \
  V3 lit = spec*shade*(1.0+tooth)+src.rgb*falloff*(1.0+tooth)*light*shade*(1.16-0.19*smoothstep(0.055,0.42,luma))*finish+glint+RGB(1.0,0.935,0.80)*shine*shade*(1.0+grain); \
  F peak = max(0.0001,max(lit.r,max(lit.g,lit.b))); \
  V3 weights = RGB(0.2126,0.7152,0.0722); \
  V3 rich = lit*(RGB(0.58,0.58,0.58)+0.42*lit/peak); \
  V3 result = rich*(dot(lit,weights)/max(0.00001,dot(rich,weights))); \
)
static const char *glsl =
  "#define vec2f vec2\n#define vec4f vec4\n"
  SOURCE(uniform highp sampler2D image_in, scene_depth;
         uniform vec4 pixel, projection_z, surface, camera_up; uniform mat4 inverse_vp;
         out vec4 frag;
         float distance_at(vec2 p) {
           float d = 2.0*texture(scene_depth,p).r-1.0;
           return (projection_z.y-d*projection_z.w)/(projection_z.x-d*projection_z.z);
         }
         float fibres(vec2 p, float strength) {)
  FIBRES(float)
  SOURCE(}
         float contact(vec2 uv, vec2 px, float z, vec3 slope, vec2 delta) {)
  CONTACT(float)
  SOURCE(}
         void main() {
           vec2 uv = v_uv;
           vec4 src = texture(image_in,uv);)
  LIGHTING(float,vec2,vec3,vec4,vec3)
  SOURCE(frag = vec4(result,src.a); });

static const char *wgsl =
  SOURCE(struct Settings { pixel: vec4f, projection_z: vec4f, surface: vec4f, camera_up: vec4f, inverse_vp: mat4x4f, };
         @group(0) @binding(0) var<uniform> u: Settings;
         @group(0) @binding(1) var image_in: texture_2d<f32>;
         @group(0) @binding(2) var scene_depth: texture_2d<f32>;
         fn distance_at(p: vec2f) -> f32 { return min(cw_load(scene_depth,p).r,1e5); }
         fn fibres(p: vec2f, strength: f32) -> f32 {)
  FIBRES(let)
  SOURCE(}
         fn contact(uv: vec2f, px: vec2f, z: f32, slope: vec3f, delta: vec2f) -> f32 {)
  CONTACT(let)
  SOURCE(}
         @fragment fn fs(@location(0) uv: vec2f) -> @location(0) vec4f {
           let pixel = u.pixel; let camera_up = u.camera_up; let surface = u.surface; let inverse_vp = u.inverse_vp; let projection_z = u.projection_z;
           let src = cw_load(image_in,uv);)
  LIGHTING(let,let,let,let,vec3f)
  SOURCE(return vec4f(result,src.a); });

static void finish(cw_pass_ctx *ctx, void *user) {
  static unsigned program;
  bool web = cw_gpu_backend() == CW_GPU_WEBGPU;
  if (!program) {
    program = web ? cw_pass_program_wgsl("boardkit_finish", wgsl) : cw_pass_program("boardkit_finish", glsl);
    if (!program) CW_FATAL("boardkit: cannot compile tabletop lighting");
  }
  cw_pass_bind_target(ctx, ctx->dst);
  cw_pass_use(program);
  cw_pass_bind_texture(0, ctx->src->tex);
  cw_pass_bind_texture(1, ctx->depth_tex);
  const float *p = ctx->proj.e;
  if (!web) {
    cw_pass_uniform1i(program, "image_in", 0);
    cw_pass_uniform1i(program, "scene_depth", 1);
  }
  cw_pass_uniform4f(program, "projection_z", p[10], p[14], p[11], p[15]);
  cw_pass_uniform4f(program, "camera_up", ctx->view.e[4], ctx->view.e[5], ctx->view.e[6], 1.f/p[5]);
  cw_pass_uniform_mat4(program, "inverse_vp", &ctx->inv_view_proj);
  const bk_surface *s = user;
  cw_pass_uniform4f(program, "surface", s->height, s->scale, s->grain, s->gloss);
  cw_pass_uniform4f(program, "pixel", 1.f/ctx->width, 1.f/ctx->height, 2.f/(p[5]*ctx->height), fmaxf(1.f, fabsf(s->scale)));
  cw_pass_fullscreen();
}

static bool enabled(const cw_pass_ctx *ctx, void *user) {
  (void)user;
  const char *off = cw_test_env("BK_NO_FINISH");
  return ctx->camera && !(off && strcmp(off, "1") == 0);
}

void bk_finish_install(cw_tree *tree, const bk_surface *surface) {
  if (!cw_pipeline_add_pass(cw_pipeline_of(tree), &(cw_pass_desc){
        .name = "boardkit_finish", .phase = CW_PHASE_POST, .order = 155,
        .reads = CW_RES_COLOR | CW_RES_DEPTH, .writes = CW_RES_COLOR,
        .user = (void *)surface, .webgpu = true, .active = enabled, .execute = finish }))
    CW_FATAL("boardkit: cannot install tabletop lighting");
}
