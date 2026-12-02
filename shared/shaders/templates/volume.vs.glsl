#define MAX_OBJECT_CLIP_PLANES 6 //jordan to change with the one in renderContext and globjectuniforms

// Proxy cube of the volume, drawn without face culling. The ray of each
// pixel is rebuilt in the fragment shader from v_objectPos, so it is right in
// orthographic and perspective views, and when the camera is inside the
// volume; the fragment shader keeps only the fragment at the ray exit (back
// face), whatever the winding or the referential (mirrored or not).

out vec3 v_objectPos;  // object-space position of the proxy vertex

// clipping is done per sample along the ray (volume.fs.glsl, isClipped()),
// not on the proxy geometry: every distance is written as "not clipped"
out float gl_ClipDistance[2 + MAX_OBJECT_CLIP_PLANES];

void main()
{
    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
    v_objectPos = gl_Vertex.xyz;

    for( int i = 0; i < 2 + MAX_OBJECT_CLIP_PLANES; ++i )
        gl_ClipDistance[i] = 1.0;
}
