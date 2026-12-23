#define MAX_OBJECT_CLIP_PLANES 6 //jordan to change with the one in renderContext and globjectuniforms

uniform sampler1D u_texture1D[8]; // transfer function
uniform sampler3D u_texture3D[8]; //[0] volume, [1] gradient

uniform vec3 u_bmin;
uniform vec3 u_bmax;
uniform float u_volumeMax;
uniform float u_volumeMin;
uniform float u_paletteMin;
uniform float u_paletteMax;
uniform int   u_colorVolume; // 1 if the volume is RGB/RGBA, 0 if scalar
// rendering mode, set by the VObject (VObject::RenderMode):
// 0 = composite (default, also when the uniform is not set),
// 1 = maximum intensity projection (MIP),
// 2 = sum: palette colors added along the ray (former SumShader)
uniform int   u_renderMode;
// sampling step along the rays, in voxels (smallest voxel size), set by the
// VObject. 0 (uniform not set): half a voxel
uniform float u_stepFactor;
// opacity factor applied to the palette alpha (VObject::opacityScale())
uniform float u_opacityScale;
// lighting of the samples, composite mode (VObject::shading()): 0 off, 1 on,
// and its strength in [0, 1] (0: unlit colors, 1: fully shaded)
uniform int   u_shading;
uniform float u_shadingStrength;

uniform int   u_activeClipPlanes;
uniform vec4  u_clipPlane0;
uniform vec4  u_clipPlane1;
uniform int   u_nbObjectClipPlanes;
uniform vec4  u_objectClipPlanes[MAX_OBJECT_CLIP_PLANES];

in vec3 v_objectPos;

layout( location = 0 ) out vec4 fragColor;

// Variables of the standard templates that effect modules read. Here they
// are not varyings: main() sets them at the first visible sample, before the
// effect call (fog uses v_eyeVertexPosition, lighting-like effects use
// normal).
vec4 v_eyeVertexPosition = vec4( 0.0, 0.0, 0.0, 1.0 );
vec3 normal = vec3( 0.0, 0.0, 1.0 );

{Effect Uniforms}

{Effect Functions}

const float depthAlphaThreshold = 0.5;    // accumulated alpha giving the depth
const float earlyTerminationAlpha = 0.95; // accumulated alpha ending the ray

// ratio between the current step and the reference step (1 voxel),
// used for opacity correction. Set in main().
float g_stepRatio = 1.0;

// lighting: gradient (object space) to eye space normal, and the light.
// Set in main().
mat3 g_normalMatrix = mat3( 1.0 );
vec4 g_lightPos = vec4( 0.0, 0.0, 1.0, 0.0 );

// Lighting factor of a sample: two-sided Lambert with the window light,
// using the density gradient as normal. 1 where the gradient vanishes
// (homogeneous region: no surface to shade).
float shadeFactor( vec3 texCoord, vec4 eyePos )
{
    vec3 grad = texture( u_texture3D[1], texCoord ).xyz;
    if( dot( grad, grad ) < 1e-12 )
        return 1.0;
    vec3 n = normalize( g_normalMatrix * -grad );
    // directional light (w = 0) or point light
    vec3 l = g_lightPos.w == 0.0 ? normalize( g_lightPos.xyz )
                                 : normalize( g_lightPos.xyz - eyePos.xyz );
    float lit = 0.25 + 0.75 * abs( dot( n, l ) );   // ambient + diffuse
    return mix( 1.0, lit, clamp( u_shadingStrength, 0.0, 1.0 ) );
}

// pseudo-random value in [0, 1) per pixel, to jitter the ray start
float pixelNoise( vec2 p )
{
    return fract( sin( dot( p, vec2( 12.9898, 78.233 ) ) ) * 43758.5453 );
}

float eyeToWindowDepth( vec4 eyePos )
{
    vec4 clipPos = gl_ProjectionMatrix * eyePos;
    float ndcZ = clipPos.z / clipPos.w;
    return 0.5 * ( gl_DepthRange.diff * ndcZ + gl_DepthRange.near + gl_DepthRange.far );
}

bool intersectAABB(vec3 rayOrigin, vec3 rayDir, vec3 bmin, vec3 bmax,
                    out float tNear, out float tFar)
{
    vec3 invDir = 1.0 / rayDir;
    vec3 t0 = (bmin - rayOrigin) * invDir;
    vec3 t1 = (bmax - rayOrigin) * invDir;
    vec3 tmin = min(t0, t1);
    vec3 tmax = max(t0, t1);
    tNear = max(max(tmin.x, tmin.y), tmin.z);
    tFar  = min(min(tmax.x, tmax.y), tmax.z);
    return tNear <= tFar && tFar > 0.0;
}

bool isClipped(vec4 eyePos)
{
    if( u_activeClipPlanes >= 1 && dot(u_clipPlane0, eyePos) < 0.0 )
        return true;
    if( u_activeClipPlanes >= 2 && dot(u_clipPlane1, eyePos) < 0.0 )
        return true;


    for( int i = 0; i < MAX_OBJECT_CLIP_PLANES; ++i )
    {
        if( i >= u_nbObjectClipPlanes )
            break;
        if( dot(u_objectClipPlanes[i], eyePos) < 0.0 )
            return true;
    }

    return false;
}

vec4 transferFunction( float raw )
{
    float density  = (raw - u_volumeMin) / max(u_volumeMax - u_volumeMin, 1e-6);
    float paletteT = clamp((density - u_paletteMin) / max(u_paletteMax - u_paletteMin, 1e-6), 0.0, 1.0);
    return texture( u_texture1D[0], paletteT );
}

// value of the volume at a sample: the scalar in .r, or for a color volume
// the color (rgb) and alpha (a)
vec4 rawSample( vec3 texCoord )
{
    vec4 voxel = texture( u_texture3D[0], texCoord );
    if( u_colorVolume != 0 )
        // premultiplied texture: recover the correctly interpolated color
        return vec4( min( voxel.rgb / max( voxel.a, 1e-4 ), vec3(1.0) ),
                     voxel.a );
    return voxel;
}

// color of a value through the palette (no opacity correction)
vec4 sampleColor( vec4 raw )
{
    if( u_colorVolume != 0 )
        return vec4( transferFunction( raw.r ).r,
                     transferFunction( raw.g ).g,
                     transferFunction( raw.b ).b,
                     transferFunction( raw.a ).a );
    return transferFunction( raw.r );
}

// intensity compared by the MIP: the value, or for a color volume its
// brightest channel
float intensity( vec4 raw )
{
    return u_colorVolume != 0 ? max( max( raw.r, raw.g ), raw.b ) : raw.r;
}

float sampleAlpha( vec3 texCoord, vec4 eyePos, out vec4 tf )
{
    tf = vec4(0.0);
    if( isClipped(eyePos) )
        return 0.0;

    tf = sampleColor( rawSample( texCoord ) );
    tf.a = min( tf.a * u_opacityScale, 1.0 );

    if( tf.a <= 0.01 )
        return 0.0;
    // opacity correction: palette alpha is defined for a 1-voxel step
    return 1.0 - pow( 1.0 - tf.a, g_stepRatio );
}

void main()
{
    {Effect Begin}

    // ray of this pixel, in object space, through the proxy fragment.
    // Perspective: from the camera. Orthographic: along the view direction,
    // from well in front of the box. Built from v_objectPos (exact) rather
    // than by unprojecting the near/far planes (imprecise with a far plane
    // far away).
    mat4 invMV = inverse( gl_ModelViewMatrix );
    bool perspective = gl_ProjectionMatrix[2][3] != 0.0;
    vec3 rayOrigin, rayDir;
    if( perspective )
    {
        rayOrigin = ( invMV * vec4( 0.0, 0.0, 0.0, 1.0 ) ).xyz;
        rayDir = normalize( v_objectPos - rayOrigin );
    }
    else
    {
        rayDir = normalize( ( invMV * vec4( 0.0, 0.0, -1.0, 0.0 ) ).xyz );
        rayOrigin = v_objectPos - rayDir * 2.0 * length( u_bmax - u_bmin );
    }

    float tNear, tFar;
    if( !intersectAABB( rayOrigin, rayDir, u_bmin, u_bmax, tNear, tFar ) )
        discard;
    // front and back faces of the proxy give the same ray: keep only the
    // fragment in the far half of the chord (the exit, back face), so that
    // each pixel is marched once, whatever the winding or the referential
    float tFrag = dot( v_objectPos - rayOrigin, rayDir );
    if( tFrag < 0.5 * ( tNear + tFar ) )
        discard;
    tNear = max( tNear, 0.0 );   // perspective: camera inside the box

    // step: a fraction of the smallest voxel size (half by default), opacity
    // corrected accordingly
    vec3 voxelSize = (u_bmax - u_bmin) / vec3( textureSize( u_texture3D[0], 0 ) );
    float refStep = min( min( voxelSize.x, voxelSize.y ), voxelSize.z );
    float stepFactor = u_stepFactor > 0.0 ? clamp( u_stepFactor, 0.05, 4.0 )
                                          : 0.5;
    float stepSizeMM = stepFactor * refStep;
    g_stepRatio = stepSizeMM / refStep;
    // jitter: start each ray at a random fraction of a step, so that the
    // samples of neighboring pixels are not at the same depths (regular
    // sampling makes wood-grain stripes, and dotted thin structures)
    float jitter = pixelNoise( gl_FragCoord.xy ) * stepSizeMM;
    int numSteps = int( ( tFar - tNear - jitter ) / stepSizeMM );

    vec3 entryPointObj = rayOrigin + rayDir * ( tNear + jitter );

    vec3 texCoord = ( entryPointObj - u_bmin ) / ( u_bmax - u_bmin );
    vec3 stepTex = rayDir * stepSizeMM / ( u_bmax - u_bmin );

    g_normalMatrix = transpose( inverse( mat3( gl_ModelViewMatrix ) ) );
    g_lightPos = gl_LightSource[0].position;   // eye space
    bool shading = u_shading != 0;

    vec4 currentPosEye = gl_ModelViewMatrix * vec4( entryPointObj, 1.0 );
    vec4 eyeStep = gl_ModelViewMatrix * vec4( rayDir * stepSizeMM, 0.0 );

    bool firstFound = false, depthHit = false;
    vec4 firstEye = vec4( 0.0 ), depthHitEye = vec4( 0.0 );
    vec3 hitTex = vec3( 0.0 );
    vec4 accum = vec4( 0.0 );

    // MIP: brightest sample of the ray (not clipped), and where it is
    bool mip = u_renderMode == 1;
    bool mipFound = false;
    float mipValue = 0.0;
    vec4 mipRaw = vec4( 0.0 ), mipEye = vec4( 0.0 );
    vec3 mipTex = vec3( 0.0 );

    // sum: palette colors (rgb and alpha) added along the ray, as the former
    // SumShader did with additive blending (GL_ONE, GL_ONE) of its slices.
    // Each sample is weighted by the step, in voxels, so that the result
    // does not depend on the sampling step.
    bool sum = u_renderMode == 2;
    vec4 sumAccum = vec4( 0.0 );

    for( int i = 0; i < numSteps; ++i )
    {
        // tolerance: the entry point lies on a face of the box, and float
        // rounding may put it a hair outside [0, 1]; without it the ray would
        // stop at its first sample (isolated empty pixels)
        if( any( lessThan( texCoord, vec3( -1e-3 ) ) )
            || any( greaterThan( texCoord, vec3( 1.0 + 1e-3 ) ) ) )
            break;

        if( mip )
        {
            // the whole ray is read: no accumulation, no early termination
            if( !isClipped( currentPosEye ) )
            {
                vec4 raw = rawSample( texCoord );
                float v = intensity( raw );
                if( !mipFound || v > mipValue )
                {
                    mipFound = true;
                    mipValue = v;
                    mipRaw = raw;
                    mipEye = currentPosEye;
                    mipTex = texCoord;
                }
            }
            texCoord += stepTex;
            currentPosEye += eyeStep;
            continue;
        }

        if( sum )
        {
            if( !isClipped( currentPosEye ) )
            {
                vec4 tf = sampleColor( rawSample( texCoord ) );
                // first sample that adds something: depth of the volume
                if( !firstFound && max( max( tf.r, tf.g ), tf.b ) > 1.0 / 255.0 )
                {
                    firstFound = true;
                    firstEye = currentPosEye;
                    hitTex = texCoord;
                }
                sumAccum += tf * g_stepRatio;
                // saturated (the result is clamped to 1): nothing more to add
                if( all( greaterThanEqual( sumAccum, vec4( 1.0 ) ) ) )
                    break;
            }
            texCoord += stepTex;
            currentPosEye += eyeStep;
            continue;
        }

        vec4 tf;
        float a = sampleAlpha( texCoord, currentPosEye, tf );
        if( a > 0.0 )
        {
            if( !firstFound )
            {
                firstFound = true;
                firstEye = currentPosEye;
                hitTex = texCoord;
            }
            vec3 rgb = tf.rgb;
            if( shading )
                rgb *= shadeFactor( texCoord, currentPosEye );
            accum.rgb += ( 1.0 - accum.a ) * a * rgb;
            accum.a   += ( 1.0 - accum.a ) * a;

            if( !depthHit && accum.a >= depthAlphaThreshold )
            {
                depthHit = true;
                depthHitEye = currentPosEye;
                hitTex = texCoord;
            }
        }

        if( accum.a >= earlyTerminationAlpha )
            break;

        texCoord += stepTex;
        currentPosEye += eyeStep;
    }

    vec4 color, surfaceEye;
    if( sum )
    {
        // clamped, as the framebuffer did; nothing added: nothing drawn
        color = clamp( sumAccum, 0.0, 1.0 );
        color.a = min( color.a * u_opacityScale, 1.0 );
        if( !firstFound || max( max( color.r, color.g ), color.b ) < 1.0 / 255.0 )
            discard;
        surfaceEye = firstEye;
    }
    else if( mip )
    {
        // color of the maximum through the palette, with its own alpha (no
        // opacity correction: a single sample); placed at the maximum, for
        // the depth and the effects
        if( !mipFound )
            discard;
        color = sampleColor( mipRaw );
        color.a = min( color.a * u_opacityScale, 1.0 );
        if( color.a < 1.0 / 255.0 )
            discard;   // below the palette: draws nothing, writes no depth
        surfaceEye = mipEye;
        hitTex = mipTex;
    }
    else
    {
        // empty ray: nothing to draw, and no depth either (otherwise the
        // proxy box hides what is behind it, or uses a depth peeling layer)
        if( accum.a < 1.0 / 255.0 )
            discard;
        color = vec4( accum.rgb / max( accum.a, 1e-4 ), accum.a );
        // depth and position of the volume for this pixel: where the ray
        // became mostly opaque, or else its first visible sample
        surfaceEye = depthHit ? depthHitEye : firstEye;
    }
    float fragDepth = eyeToWindowDepth( surfaceEye );
    gl_FragDepth = fragDepth;   // depth peeling refines it below

    // template variables for the effects
    v_eyeVertexPosition = surfaceEye;
    vec3 grad = texture( u_texture3D[1], hitTex ).xyz;
    vec3 eyeRay = normalize( ( gl_ModelViewMatrix * vec4( rayDir, 0.0 ) ).xyz );
    normal = dot( grad, grad ) > 1e-12 ? normalize( g_normalMatrix * -grad )
                                       : -eyeRay;

    #define PEEL_DEPTH fragDepth
    {Effect Call}
    fragColor = color;
}
