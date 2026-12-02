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

float sampleAlpha( vec3 texCoord, vec4 eyePos, out vec4 tf )
{
    tf = vec4(0.0);
    if( isClipped(eyePos) )
        return 0.0;

    vec4 voxel = texture( u_texture3D[0], texCoord );
    if( u_colorVolume != 0 )
    {
        // premultiplied texture: recover the correctly interpolated color
        vec3 color = min( voxel.rgb / max( voxel.a, 1e-4 ), vec3(1.0) );
        color.r = transferFunction( color.r ).r;
        color.g = transferFunction( color.g ).g;
        color.b = transferFunction( color.b ).b;
        float alpha = transferFunction( voxel.a ).a ;
        tf = vec4( color, alpha );
    }
    else
        tf = transferFunction( voxel.r );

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

    // step: half the smallest voxel size, opacity corrected accordingly
    vec3 voxelSize = (u_bmax - u_bmin) / vec3( textureSize( u_texture3D[0], 0 ) );
    float refStep = min( min( voxelSize.x, voxelSize.y ), voxelSize.z );
    float stepSizeMM = 0.5 * refStep;
    g_stepRatio = stepSizeMM / refStep;
    // jitter: start each ray at a random fraction of a step, so that the
    // samples of neighboring pixels are not at the same depths (regular
    // sampling makes wood-grain stripes, and dotted thin structures)
    float jitter = pixelNoise( gl_FragCoord.xy ) * stepSizeMM;
    int numSteps = int( ( tFar - tNear - jitter ) / stepSizeMM );

    vec3 entryPointObj = rayOrigin + rayDir * ( tNear + jitter );

    vec3 texCoord = ( entryPointObj - u_bmin ) / ( u_bmax - u_bmin );
    vec3 stepTex = rayDir * stepSizeMM / ( u_bmax - u_bmin );

    vec4 currentPosEye = gl_ModelViewMatrix * vec4( entryPointObj, 1.0 );
    vec4 eyeStep = gl_ModelViewMatrix * vec4( rayDir * stepSizeMM, 0.0 );

    bool firstFound = false, depthHit = false;
    vec4 firstEye = vec4( 0.0 ), depthHitEye = vec4( 0.0 );
    vec3 hitTex = vec3( 0.0 );
    vec4 accum = vec4( 0.0 );

    for( int i = 0; i < numSteps; ++i )
    {
        // tolerance: the entry point lies on a face of the box, and float
        // rounding may put it a hair outside [0, 1]; without it the ray would
        // stop at its first sample (isolated empty pixels)
        if( any( lessThan( texCoord, vec3( -1e-3 ) ) )
            || any( greaterThan( texCoord, vec3( 1.0 + 1e-3 ) ) ) )
            break;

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
            accum.rgb += ( 1.0 - accum.a ) * a * tf.rgb;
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

    // empty ray: nothing to draw, and no depth either (otherwise the proxy
    // box hides what is behind it, or uses a depth peeling layer)
    if( accum.a < 1.0 / 255.0 )
        discard;

    // depth and position of the volume for this pixel: where the ray became
    // mostly opaque, or else its first visible sample
    vec4 surfaceEye = depthHit ? depthHitEye : firstEye;
    float fragDepth = eyeToWindowDepth( surfaceEye );
    gl_FragDepth = fragDepth;   // depth peeling refines it below

    // template variables for the effects
    v_eyeVertexPosition = surfaceEye;
    vec3 grad = texture( u_texture3D[1], hitTex ).xyz;
    vec3 eyeRay = normalize( ( gl_ModelViewMatrix * vec4( rayDir, 0.0 ) ).xyz );
    normal = dot( grad, grad ) > 1e-12
        ? normalize( transpose( inverse( mat3( gl_ModelViewMatrix ) ) ) * -grad )
        : -eyeRay;

    vec4 color = vec4( accum.rgb / max( accum.a, 1e-4 ), accum.a );

    #define PEEL_DEPTH fragDepth
    {Effect Call}
    fragColor = color;
}
