#define MAX_TEXTURE_UNITS 8
#define MAX_OBJECT_CLIP_PLANES 6 //jordan to change with the one in renderContext and globjectuniforms

uniform int   u_activeClipPlanes;
uniform vec4  u_clipPlane0;
uniform vec4  u_clipPlane1;
uniform int   u_nbObjectClipPlanes;
uniform vec4  u_objectClipPlanes[MAX_OBJECT_CLIP_PLANES];

// "no lighting" flag set by the drawing code with glVertexAttrib1f(), bound
// to location 6 by the builder (anatomist::shaderattributes::Unlit)
in float a_unlit;

out VertexData {
    vec4 v_color;
    vec3 v_normal;
    flat vec3 v_normalFlat;
    flat float v_unlit;
    vec3 v_texcoord[MAX_TEXTURE_UNITS];
    vec4 v_eyeVertexPosition;
    vec3 v_directionLight;
};

out float gl_ClipDistance[2 + MAX_OBJECT_CLIP_PLANES]; 

{Illumination Model Uniforms}
{Effect Uniforms}

{Illumination Model Functions}
{Effect Functions}

void main()
{
    {Illumination Model Begin}
    {Effect Begin}

    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
    v_eyeVertexPosition = gl_ModelViewMatrix * gl_Vertex;
    v_directionLight = normalize(gl_LightSource[0].position.xyz);
    vec4 normal = vec4(0., 0., 0., 0.);
    normal.xyz = gl_Normal;
    v_normal = normalize( gl_NormalMatrix * normal.xyz );
    v_normalFlat = v_normal;
    v_color = gl_Color;
    v_unlit = a_unlit;
    v_texcoord[0] = (gl_TextureMatrix[0] * gl_MultiTexCoord0).xyz;
    v_texcoord[1] = (gl_TextureMatrix[1] * gl_MultiTexCoord1).xyz;
    v_texcoord[2] = (gl_TextureMatrix[2] * gl_MultiTexCoord2).xyz;
    v_texcoord[3] = (gl_TextureMatrix[3] * gl_MultiTexCoord3).xyz;
    v_texcoord[4] = (gl_TextureMatrix[4] * gl_MultiTexCoord4).xyz;
    v_texcoord[5] = (gl_TextureMatrix[5] * gl_MultiTexCoord5).xyz;
    v_texcoord[6] = (gl_TextureMatrix[6] * gl_MultiTexCoord6).xyz;
    v_texcoord[7] = (gl_TextureMatrix[7] * gl_MultiTexCoord7).xyz;

    // modules may change the outputs above (position, normal, color...)
    {Illumination Model Call}
    {Effect Call}

    gl_ClipDistance[0] = (u_activeClipPlanes >= 1) ? dot(u_clipPlane0, v_eyeVertexPosition) : 1.0;
    gl_ClipDistance[1] = (u_activeClipPlanes >= 2) ? dot(u_clipPlane1, v_eyeVertexPosition) : 1.0;
    
    for (int i = 0; i < MAX_OBJECT_CLIP_PLANES; ++i)
    {
        gl_ClipDistance[2 + i] = (i < u_nbObjectClipPlanes) ? dot(u_objectClipPlanes[i], v_eyeVertexPosition) : 1.0;
    }
}
