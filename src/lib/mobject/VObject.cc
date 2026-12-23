/* This software and supporting documentation are distributed by
*     Institut Federatif de Recherche 49
*     CEA/NeuroSpin, Batiment 145,
*     91191 Gif-sur-Yvette cedex
*     France
*
* This software is governed by the CeCILL-B license under
* French law and abiding by the rules of distribution of free software.
* You can  use, modify and/or redistribute the software under the
* terms of the CeCILL-B license as circulated by CEA, CNRS
* and INRIA at the following URL "http://www.cecill.info".
*
* As a counterpart to the access to the source code and  rights to copy,
* modify and redistribute granted by the license, users are provided only
* with a limited warranty  and the software's author,  the holder of the
* economic rights,  and the successive licensors  have only  limited
* liability.
*
* In this respect, the user's attention is drawn to the risks associated
* with loading,  using,  modifying and/or developing or reproducing the
* software by the user in light of its specific status of free software,
* that may mean  that it is complicated to manipulate,  and  that  also
* therefore means  that it is reserved for developers  and  experienced
* professionals having in-depth computer knowledge. Users are therefore
* encouraged to load and test the software's suitability as regards their
* requirements in conditions enabling the security of their systems and/or
* data to be ensured and,  more generally, to use and operate it in the
* same conditions as regards security.
*
* The fact that you are presently reading this means that you have had
* knowledge of the CeCILL-B license and that you accept its terms.
*/

#include <anatomist/mobject/VObject.h>
#include <anatomist/window/volumeRenderingWindow.h>
#include <anatomist/color/objectPalette.h>
#include <anatomist/object/actions.h>
#include <anatomist/color/Material.h>
#include <anatomist/window/viewstate.h>
#include <anatomist/window3D/renderContext.h>
#include <anatomist/volume/Volume.h>
#include <anatomist/window/glcaps.h>
#include <anatomist/control/qObjTree.h>
#include <anatomist/application/settings.h>
#include <anatomist/application/Anatomist.h>
#include <anatomist/color/paletteList.h>
#include <anatomist/color/colortraits.h>
#include <anatomist/reference/Geometry.h>
#include <aims/math/mathelem.h>
#include <graph/tree/tree.h>
#include <algorithm>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <limits>

#include <QOpenGLShaderProgram>

using namespace anatomist;
using namespace std;

namespace
{
  /* Registers the "VObject" object type and its context menu:
     - File > Save,
     - Color > Palette (the palette drives the transfer function, texture 2),
       Material,
     - Fusion > Volume rendering properties (rendering mode, sampling step).
     Called once, through VObject::classType().
  */
  int registerClass()
  {
    int type = AObject::registerObjectType( "VObject" );

    carto::rc_ptr<ObjectMenu> om = AObject::getObjectMenu( "VObject" );
    if( !om )
    {
      om.reset( new ObjectMenu );
      AObject::setObjectMenu( "VObject", om );
    }

    vector<string> vl;
    om->insertItem( vl, "File" );
    vl.push_back( "File" );
    om->insertItem( vl, "Save", &ObjectActions::saveStatic );
    vl.clear();
    om->insertItem( vl, "Color" );
    vl.push_back( "Color" );
    om->insertItem( vl, "Palette", ObjectActions::colorPaletteMenuCallback() );
    om->insertItem( vl, "Material", ObjectActions::colorMaterialMenuCallback() );
    vl.clear();
    om->insertItem( vl, QT_TRANSLATE_NOOP( "QSelectMenu", "Fusion" ) );
    vl.push_back( "Fusion" );
    om->insertItem( vl, QT_TRANSLATE_NOOP( "QSelectMenu",
                                           "Volume rendering properties" ),
                    &VObject::volumeRenderingProperties );
    vl.clear();

    return type;
  }

  /* Compute shader building the density gradient texture (texture 1).

     One thread per voxel, work groups of 8x8x8 threads. For each voxel,
     the gradient is estimated with central differences at a distance of
     u_offset voxels along each axis:

       g.x = v(x+k, y, z) - v(x-k, y, z)   (same for y and z)

     - The volume is read with texelFetch (exact voxel values, no
       filtering). Coordinates are clamped to the volume bounds, which
       reproduces GL_CLAMP_TO_EDGE at the borders.
     - Raw volume values are used (not normalized) and the result is not
       divided by 2k: only the gradient direction matters for shading.
     - The result is written with imageStore into an RGBA16F image
       (image formats require 4 components; w is unused).
     - Threads outside the volume (extra threads due to the rounded-up
       dispatch size) exit immediately.

     Requires OpenGL 4.3 (compute shaders).
  */
  const char *gradientComputeSource = R"(
    #version 430
    layout( local_size_x = 8, local_size_y = 8, local_size_z = 8 ) in;

    uniform sampler3D u_volume;
    layout( rgba16f, binding = 0 ) uniform writeonly image3D u_gradient;
    uniform int u_offset;
    uniform int u_channel; // 0=scalar, 3=RGBA

    float voxel( ivec3 p, ivec3 dim )
    {
      vec4 v = texelFetch( u_volume, clamp( p, ivec3(0), dim - 1 ), 0 );
      return u_channel == 3 ? v.a : v.r;
    }

    void main()
    {
      ivec3 dim = textureSize( u_volume, 0 );
      ivec3 p = ivec3( gl_GlobalInvocationID );
      if( any( greaterThanEqual( p, dim ) ) )
        return;

      int k = u_offset;
      vec3 g = vec3( voxel( p + ivec3(k,0,0), dim ) - voxel( p - ivec3(k,0,0), dim ),
                    voxel( p + ivec3(0,k,0), dim ) - voxel( p - ivec3(0,k,0), dim ),
                    voxel( p + ivec3(0,0,k), dim ) - voxel( p - ivec3(0,0,k), dim ) );
      imageStore( u_gradient, p, vec4( g, 0.0 ) );
    }
  )";

   /* True if compute shaders can be used in the current OpenGL context
     (OpenGL 4.3 or later). False on older drivers, in which case the CPU fallback is used.
  */
  bool gpuGradientAvailable()
  {
    return QOpenGLContext::currentContext()
        && QOpenGLShader::hasOpenGLShaders( QOpenGLShader::Compute );
  }

  /* Sets the common parameters of the VObject textures on the currently
     bound texture of the given target (GL_TEXTURE_1D or GL_TEXTURE_3D):
     clamp-to-edge wrapping on every relevant axis, and linear filtering
     (trilinear interpolation for 3D textures), or nearest if \p nearest
     (VObject::Nearest interpolation).
  */
  void setTextureParams( GLenum target, bool nearest = false )
  {
    glTexParameteri( target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
    if( target == GL_TEXTURE_3D )
    {
      glTexParameteri( target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
      glTexParameteri( target, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE );
    }
    GLint filter = nearest ? GL_NEAREST : GL_LINEAR;
    glTexParameteri( target, GL_TEXTURE_MIN_FILTER, filter );
    glTexParameteri( target, GL_TEXTURE_MAG_FILTER, filter );
  }

  /* CPU fallback for the gradient texture (texture 1), used when compute
     shaders are not available or failed.

     Computes exactly the same central differences as the compute shader
     (same offset, same border clamping), then uploads the result into the
     given texture as GL_RGB16F.

     \param buffer          volume values, x-fastest order (dimx*dimy*dimz)
     \param gradientOffset  distance in voxels used for central differences
     \param gradientTex     GL texture to fill (allocated by GLComponent)
  */
  bool computeGradientCPU( const std::vector<float> & buffer,
                           unsigned dimx, unsigned dimy, unsigned dimz, const int gradientOffset,
                           GLuint gradientTex )
  {
    const int sx = int( dimx ), sy = int( dimy ), sz = int( dimz );
    auto at = [&]( int x, int y, int z ) -> float
    {
      x = std::clamp( x, 0, sx - 1 );
      y = std::clamp( y, 0, sy - 1 );
      z = std::clamp( z, 0, sz - 1 );
      return buffer[ size_t(z) * sx * sy + size_t(y) * sx + x ];
    };

    std::vector<float> gradient( 3 * size_t( sx ) * sy * sz );
    const int k = gradientOffset;

    for( int z = 0; z < sz; ++z )
      for( int y = 0; y < sy; ++y )
        for( int x = 0; x < sx; ++x )
        {
          size_t idx = 3 * ( size_t(z) * sx * sy + size_t(y) * sx + x );
          gradient[idx]     = at( x + k, y, z ) - at( x - k, y, z );
          gradient[idx + 1] = at( x, y + k, z ) - at( x, y - k, z );
          gradient[idx + 2] = at( x, y, z + k ) - at( x, y, z - k );
        }

    glBindTexture( GL_TEXTURE_3D, gradientTex );
    setTextureParams( GL_TEXTURE_3D );
    GLCaps::glTexImage3D( GL_TEXTURE_3D, 0, GL_RGB16F, dimx, dimy, dimz, 0,
                          GL_RGB, GL_FLOAT, gradient.data() );
    return true;
  }


  /* Computes the gradient texture (texture 1) on the GPU with a compute
     shader, directly from the volume texture: no CPU computation and no
     CPU-to-GPU transfer of the gradient.

     Returns false if compute shaders cannot be used (compilation/link
     failure, dispatch error). The caller is then expected to use the CPU
     fallback, computeGradientCPU().

     \param program         compute shader program, compiled and linked on
                            first use, then reused
     \param programFailed   set to true if compilation/link failed, so that
                            it is not retried on every rebuild
     \param gradientOffset  distance in voxels used for central differences
     \param gradientTex     GL texture to fill (allocated by GLComponent)
     \param volumeTex       GL texture holding the volume data (texture 0)

     The GL state modified here (current program, active texture unit,
     image unit 0) is saved and restored, since this function runs while
     the rendering GL lists are being built.
  */
  bool computeGradientGPU( carto::rc_ptr<QOpenGLShaderProgram> & program,
                           bool & programFailed,
                           unsigned dimx, unsigned dimy, unsigned dimz, const int gradientOffset, int channel,
                           GLuint gradientTex, GLuint volumeTex )
  {
    if( programFailed )
      return false;

    if( program.isNull() )
    {
      program.reset( new QOpenGLShaderProgram );
      if( !program->addShaderFromSourceCode( QOpenGLShader::Compute,
                                             gradientComputeSource )
          || !program->link() )
      {
        std::cerr << "VObject: gradient compute shader failed: "
                  << program->log().toStdString() << std::endl;
        program.reset( 0 );
        programFailed = true;
        return false;
      }
    }

    QOpenGLExtraFunctions *f = QOpenGLContext::currentContext()->extraFunctions();

    GLint prevProgram = 0, prevActiveTex = 0;
    glGetIntegerv( GL_CURRENT_PROGRAM, &prevProgram );
    glGetIntegerv( GL_ACTIVE_TEXTURE, &prevActiveTex );

    glBindTexture( GL_TEXTURE_3D, gradientTex );
    f->glTexStorage3D( GL_TEXTURE_3D, 1, GL_RGBA16F, dimx, dimy, dimz );
    setTextureParams( GL_TEXTURE_3D );

    f->glActiveTexture( GL_TEXTURE0 );
    glBindTexture( GL_TEXTURE_3D, volumeTex );

    program->bind();
    program->setUniformValue( "u_volume", 0 );
    program->setUniformValue( "u_offset", gradientOffset );
    program->setUniformValue( "u_channel", channel );
    f->glBindImageTexture( 0, gradientTex, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F );

    f->glDispatchCompute( ( dimx + 7 ) / 8, ( dimy + 7 ) / 8, ( dimz + 7 ) / 8 );
    f->glMemoryBarrier( GL_TEXTURE_FETCH_BARRIER_BIT );

    f->glBindImageTexture( 0, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F );
    f->glUseProgram( prevProgram );
    f->glActiveTexture( prevActiveTex );
    glBindTexture( GL_TEXTURE_3D, gradientTex );

    GLenum err = glGetError();
    if( err != GL_NO_ERROR )
    {
      std::cerr << "VObject: gradient compute dispatch failed: "
                << gluErrorString( err ) << std::endl;
      return false;
    }
    return true;
  }


  /* Reads a volume of voxel type T into a float buffer.

     \param dimx, dimy, dimz  output: volume dimensions in voxels
     \param volumeMax         output: maximum voxel value, used to normalize
                              densities in the shader
     \param buffer            output: voxel values in x-fastest order, as
                              expected by glTexImage3D
  */
  template <typename T>
  void readVolume( AVolume<T> *avol, unsigned & dimx, unsigned & dimy,
                   unsigned & dimz, float & volumeMax, float & volumeMin, std::vector<float> & buffer,
                   const std::vector<int> & time )
  {
    std::vector<int> pos( time.size() + 3 );
    std::vector<int> vsize = avol->volume()->getSize();
    std::vector<int> size( vsize );
    size.resize( 3 + time.size() );
    pos[0] = 0;
    pos[1] = 0;
    pos[2] = 0;
    for( unsigned i=0; i<time.size(); ++i )
    {
      pos[i+3] = std::min( time[i], vsize[i+3] - 1 );
      size[i+3] = 1;
    }
    // 3D view in the volume
    carto::Volume<T> vol( avol->volume(), pos, size );
    dimx = size[0];
    dimy = size[1];
    dimz = size[2];

    buffer.resize( size_t(dimx) * dimy * dimz );
    float vmax = std::numeric_limits<float>::lowest();
    float vmin = std::numeric_limits<float>::max();
    size_t i = 0;
    for( unsigned z=0; z<dimz; ++z )
      for( unsigned y=0; y<dimy; ++y )
        for( unsigned x=0; x<dimx; ++x, ++i )
        {
          float v = float( vol.at( x, y, z ) );
          buffer[i] = v;
          if( v > vmax ) vmax = v;
          if( v < vmin ) vmin = v;
        }
    volumeMax = vmax;
    volumeMin = vmin;
  }

   /* Reads any supported scalar volume into a float buffer, dispatching on
     the voxel type.

     Supported types: int8_t, uint8_t, int16_t, uint16_t, int32_t, uint32_t,
     float, double. Returns false for any other object (RGB/RGBA volumes,
     2D fusions, other sliceable objects).
  */
  bool readVolumeAsFloat( AObject *obj, unsigned & dimx, unsigned & dimy,
                          unsigned & dimz, float & volumeMax, float & volumeMin,
                          std::vector<float> & buffer,
                          const std::vector<int> & time )
  {
    if( auto *a = dynamic_cast<AVolume<int8_t> *>( obj ) )        readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else if( auto *a = dynamic_cast<AVolume<uint8_t> *>( obj ) )  readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else if( auto *a = dynamic_cast<AVolume<int16_t> *>( obj ) )  readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else if( auto *a = dynamic_cast<AVolume<uint16_t> *>( obj ) ) readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else if( auto *a = dynamic_cast<AVolume<int32_t> *>( obj ) )  readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else if( auto *a = dynamic_cast<AVolume<uint32_t> *>( obj ) ) readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else if( auto *a = dynamic_cast<AVolume<float> *>( obj ) )    readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else if( auto *a = dynamic_cast<AVolume<double> *>( obj ) )   readVolume( a, dimx, dimy, dimz, volumeMax, volumeMin, buffer, time );
    else
    {
      return false;
    }
    return true;
  }

  /* Alpha of an RGB voxel, as in the former VolRender (color norm),
     clamped: the norm can reach 441.
  */
  inline uint8_t normAlpha( uint8_t r, uint8_t g, uint8_t b )
  {
    return uint8_t( std::min( std::sqrt( float( r * r + g * g + b * b ) ),
                              255.f ) );
  }

  inline AimsRGBA toRGBA( const AimsRGB & c )
  {
    return AimsRGBA( c.red(), c.green(), c.blue(),
                     normAlpha( c.red(), c.green(), c.blue() ) );
  }

  inline AimsRGBA toRGBA( const AimsRGBA & c )
  {
    return c;
  }

  /* Copies an RGB or RGBA volume into an RGBA8 buffer (x-fastest order).
     \param recomputeAlpha  replace alpha with the color norm (used for
                            non-transparent sliceable objects)
  */
  template <typename T>
  void copyColorVolume( const carto::rc_ptr<carto::Volume<T> > & vol,
                        bool recomputeAlpha,
                        unsigned & dimx, unsigned & dimy, unsigned & dimz,
                        std::vector<uint8_t> & buffer,
                        const std::vector<int> & time )
  {
    std::vector<int> pos( time.size() + 3 );
    std::vector<int> vsize = vol->getSize();
    std::vector<int> size( vsize );
    size.resize( 3 + time.size() );
    pos[0] = 0;
    pos[1] = 0;
    pos[2] = 0;
    for( unsigned i=0; i<time.size(); ++i )
    {
      pos[i+3] = std::min( time[i], vsize[i+3] - 1 );
      size[i+3] = 1;
    }
    // 3D view in the volume
    carto::Volume<T> view( vol, pos, size );
    dimx = size[0];
    dimy = size[1];
    dimz = size[2];
    buffer.resize( 4 * size_t( dimx ) * dimy * dimz );
    uint8_t *p = buffer.data();
    for( unsigned z=0; z<dimz; ++z )
      for( unsigned y=0; y<dimy; ++y )
        for( unsigned x=0; x<dimx; ++x )
        {
          AimsRGBA c = toRGBA( view.at( x, y, z ) );
          if( recomputeAlpha )
            c.alpha() = normAlpha( c.red(), c.green(), c.blue() );
          *p++ = c.red();
          *p++ = c.green();
          *p++ = c.blue();
          *p++ = c.alpha();
        }
  }

  /* Reads a color object into an RGBA8 buffer:
     - AVolume<AimsRGB>: alpha = color norm
     - AVolume<AimsRGBA>: alpha kept as is
     Must be called after readVolumeAsFloat() failed, since scalar volumes
     are also sliceable.
  */
  bool readColorVolume( AObject *obj,
                        unsigned & dimx, unsigned & dimy, unsigned & dimz,
                        std::vector<uint8_t> & buffer,
                        const std::vector<int> & time )
  {
    if( auto *a = dynamic_cast<AVolume<AimsRGB> *>( obj ) )
    {
      copyColorVolume( a->volume(), false, dimx, dimy, dimz, buffer, time );
      return true;
    }
    if( auto *a = dynamic_cast<AVolume<AimsRGBA> *>( obj ) )
    {
      copyColorVolume( a->volume(), false, dimx, dimy, dimz, buffer, time );
      return true;
    }

    return false;
  }
}

struct VObject::Private
{
  Private();
  ~Private();

  AObject *object;
  Point3df bmin;
  Point3df bmax;
  unsigned dimx, dimy, dimz;
  bool colorVolume;  // true if the volume is RGB or RGBA, false if scalar
  float volumeMax;
  float volumeMin;
  GLuint volumeTex;
  carto::rc_ptr<QOpenGLShaderProgram> gradientProgram;
  bool gradientProgramFailed;   
  // rendering options (volume rendering properties window)
  VObject::RenderMode renderMode = VObject::Composite;
  float samplingStep = 0.5f;   // in voxels
  float opacityScale = 1.f;
  bool shading = false;
  float shadingStrength = 0.7f;
  VObject::Interpolation interpolation = VObject::Linear;
};

VObject::Private::Private()
  : object( 0 ), bmin( 0, 0, 0 ), bmax( 0, 0, 0 ), dimx( 0 ), dimy( 0 ), dimz( 0 ), colorVolume(false), volumeMax( 1.0f ), volumeMin(0.0f), volumeTex( 0 ), gradientProgramFailed( false )
{
}

VObject::Private::~Private()
{
}


VObject::VObject( AObject * vol )
  : ObjectVector(), GLComponent(), d( new Private )
{
  _type = classType();

  if( QObjectTree::TypeNames.find( _type ) == QObjectTree::TypeNames.end() )
  {
    string str = Settings::findResourceFile( "icons/list_volrender.png" );
    if( !QObjectTree::TypeIcons[ _type ].load( str.c_str() ) )
    {
      QObjectTree::TypeIcons.erase( _type );
      cerr << "Icon " << str.c_str() << " not found\n";
    }

    QObjectTree::TypeNames[ _type ] = "Volume Rendering";
  }

  d->object = vol;

  glAddTextures( 3 );

  for( unsigned t = 0; t < 3; ++t )
  {
    GLComponent::TexExtrema & te = glTexExtrema( t );
    te.min.push_back( 0 );
    te.max.push_back( 1 );
    te.minquant.push_back( 0 );
    te.maxquant.push_back( 1 );
    te.scaled = false;
  }


  GetMaterial().setRenderProperty( Material::RenderFaceCulling, 0 );

  insert( vol );

  createDefaultPalette();
  adjustPalette();
  setReferentialInheritance( vol );
}

VObject::~VObject()
{
  if( QOpenGLContext::currentContext() )
  {
    if( d->volumeTex )
      glDeleteTextures( 1, &d->volumeTex );
  }
  delete d;
}

int VObject::classType()
{
  static int _classType = registerClass();
  return _classType;
}

const GLComponent* VObject::glAPI() const
{
  return this;
}

GLComponent* VObject::glAPI()
{
  return this;
}


bool VObject::render( PrimList & prim, RenderContext & rc )
{
  return AObject::render( prim, rc );
}

bool VObject::CanRemove( AObject * )
{
  return false;
}

Tree* VObject::optionTree() const
{
  return AObject::optionTree();
}


const AObjectPalette* VObject::glPalette( unsigned ) const
{
  return getOrCreatePalette();
}

unsigned VObject::glDimTex( const ViewState &, unsigned tex) const
{
  switch( tex )
  {
    case 0:  return 3;   // volume
    case 1:  return 3;   // gradient
    case 2:  return 1;   // transfert function
    default: return 0;
  }
  
}

bool VObject::glMakeTexImage( const ViewState & state, const GLTexture & gltex,
                              unsigned tex) const
{
  if( !checkObject() )
    return false;

  GLuint texName = gltex.item();
  GLCaps::glActiveTexture( GLCaps::textureID( 0 ) );
  glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );

  bool ok = false;
  switch( tex )
  {
    case 0: ok = makeVolumeTexture( texName, state ); break;
    case 1: ok = makeGradientTexture( texName, state ); break;
    case 2: ok = makeTransferFunctionTexture( texName ); break;
    default: return false;
  }

  GLenum status = glGetError();
  if( status != GL_NO_ERROR )
  {
    std::cerr << "VObject::glMakeTexImage(" << tex << "): upload failed: "
              << gluErrorString( status ) << std::endl;
    return false;
  }
  return ok;
}


std::vector<int> VObject::getTimeStep( const ViewState & state ) const
{
  std::vector<float> timedims = state.timedims;
  std::vector<int> time(timedims.size());
  std::vector<float> vs = voxelSize();
  float s;
  for(unsigned i=0; i<timedims.size(); ++i)
  {
    if( i >= vs.size() - 3 )
      s = 1.;
    else
      s = vs[i + 3];
    time[i] = int(round(timedims[i] / s));
  }

  return time;
}


std::vector<float> VObject::voxelSize() const
{
  return d->object->voxelSize();
}


// ---- tex 0 : volume ----
bool VObject::makeVolumeTexture(GLuint texName, const ViewState &state ) const
{
  GLComponent::TexExtrema & te
    = const_cast<VObject*>( this )->glTexExtrema( 0 );

  std::vector<float> fbuf;
  std::vector<uint8_t> cbuf;
  std::vector<int> time = getTimeStep( state );

  if( readVolumeAsFloat( d->object, d->dimx, d->dimy, d->dimz,
                         d->volumeMax, d->volumeMin, fbuf, time ) )
  {
    d->colorVolume = false;
    glBindTexture( GL_TEXTURE_3D, texName );
    setTextureParams( GL_TEXTURE_3D, d->interpolation == Nearest );
    GLCaps::glTexImage3D( GL_TEXTURE_3D, 0, GL_R32F, d->dimx, d->dimy,
                          d->dimz, 0, GL_RED, GL_FLOAT, fbuf.data() );
    te.minquant[0] = d->volumeMin;
    te.maxquant[0] = d->volumeMax;
  }
  else if( readColorVolume( d->object, d->dimx, d->dimy, d->dimz, cbuf,
                            time ) )
  {
    d->colorVolume = true;
    // GL_RGBA8 is sampled normalized in [0,1]
    d->volumeMin = 0.f;
    d->volumeMax = 1.f;
    // premultiplied alpha: trilinear filtering no longer mixes the color
    // of opaque voxels with the (black) color of transparent neighbors
    for( size_t i = 0; i < cbuf.size(); i += 4 )
    {
      unsigned a = cbuf[i + 3];
      cbuf[i]     = uint8_t( ( cbuf[i]     * a + 127 ) / 255 );
      cbuf[i + 1] = uint8_t( ( cbuf[i + 1] * a + 127 ) / 255 );
      cbuf[i + 2] = uint8_t( ( cbuf[i + 2] * a + 127 ) / 255 );
    }
    glBindTexture( GL_TEXTURE_3D, texName );
    setTextureParams( GL_TEXTURE_3D, d->interpolation == Nearest );
    GLCaps::glTexImage3D( GL_TEXTURE_3D, 0, GL_RGBA8, d->dimx, d->dimy,
                          d->dimz, 0, GL_RGBA, GL_UNSIGNED_BYTE, cbuf.data() );
    // value range of the former VolRender for color volumes
    te.minquant[0] = 0;
    te.maxquant[0] = 255;
  }
  else
  {
    std::cerr << "VObject: unsupported volume type\n";
    return false;
  }

  d->volumeTex = texName;
  return true;
}

// ---- tex 1 : gradient ----
bool VObject::makeGradientTexture(GLuint texName,
                                  const ViewState &state ) const
{
   if( !d->volumeTex )
  {
    std::cerr << "VObject: gradient requested before volume texture\n";
    return false;
  }

  const int gradientOffset = 3; // offset for gradient computation (in voxels)
  // color volumes: gradient of the opacity (alpha channel, in [0,1])
  const int channel = d->colorVolume ? 3 : 0;
  std::vector<int> time = getTimeStep(state);

  bool ok = false;
  if( gpuGradientAvailable() && !d->gradientProgramFailed )
    ok = computeGradientGPU( d->gradientProgram, d->gradientProgramFailed,
                             d->dimx, d->dimy, d->dimz, gradientOffset,
                             channel, texName, d->volumeTex );

  if( !ok )   // CPU fallback
  {
    std::vector<float> buffer;
    unsigned dx, dy, dz;
    if( d->colorVolume )
    {
      std::vector<uint8_t> rgba;
      if( !readColorVolume( d->object, dx, dy, dz, rgba, time ) )
        return false;
      buffer.resize( rgba.size() / 4 );
      for( size_t i = 0; i < buffer.size(); ++i )
        buffer[i] = rgba[4 * i + 3] / 255.f;   // same scale as the GPU fetch
    }
    else
    {
      float vmax, vmin;
      if( !readVolumeAsFloat( d->object, dx, dy, dz, vmax, vmin, buffer,
                              time ) )
        return false;
    }
    ok = computeGradientCPU( buffer, dx, dy, dz, gradientOffset, texName );
  }

  return ok;
  }

  

// ---- tex 2 : transfert function (palette) ----
bool VObject::makeTransferFunctionTexture( GLuint texName ) const
{
  const AObjectPalette *objpal = getOrCreatePalette();
  if( !objpal || !objpal->colors() )
    return false;

  const carto::Volume<AimsRGBA> *cols = objpal->colors();
  int N = cols->getSizeX();

  float pmin = objpal->min1();
  float pmax = objpal->max1();
  if( objpal->zeroCenteredAxis1() )
  {
    pmax = std::max( std::abs(pmin), std::abs(pmax) );
    pmin = - pmax;
  }
  ColorTraits<float>	coltraits(
    objpal, -int(N / 2), int((N - 1) / 2),
    pmin,
    pmax,
    objpal->relValue1( static_cast<const GLComponent *>( this ), 0. ) );
  std::vector<unsigned char> data( N * 4 );
  for( int i = 0; i < N; ++i )
  {
    // AimsRGBA rgb = cols->at( i );
    AimsRGBA rgb = coltraits.color( i - int(N/2) );
    data[i*4+0] = rgb.red();
    data[i*4+1] = rgb.green();
    data[i*4+2] = rgb.blue();
    data[i*4+3] = rgb.alpha(); 
  }

  glBindTexture( GL_TEXTURE_1D, texName );
  // nearest: a label value maps to its own palette color, not a mix of two
  setTextureParams( GL_TEXTURE_1D, d->interpolation == Nearest );
  glTexImage1D( GL_TEXTURE_1D, 0, GL_RGBA, N, 0, GL_RGBA,
                GL_UNSIGNED_BYTE, data.data() );
  return true;
}


bool VObject::glMakeBodyGLL( const ViewState &, const GLList & gllist ) const
{
  if( !checkObject() )
    return false;

  float x0 = d->bmin[0], y0 = d->bmin[1], z0 = d->bmin[2];
  float x1 = d->bmax[0], y1 = d->bmax[1], z1 = d->bmax[2];

  glNewList( gllist.item(), GL_COMPILE );
  glPushAttrib( GL_ENABLE_BIT );
  for( unsigned i = 0; i<2+ 6; ++i ) //jordan to change with the one in renderContext and globjectuniforms
    glDisable(GL_CLIP_DISTANCE0+i);
  glDisable( GL_CULL_FACE );
  
  glBegin( GL_QUADS );

  // front
  glVertex3f( x0, y0, z1 );
  glVertex3f( x0, y1, z1 );
  glVertex3f( x1, y1, z1 );
  glVertex3f( x1, y0, z1 );

  // back
  glVertex3f( x1, y0, z0 );
  glVertex3f( x1, y1, z0 );
  glVertex3f( x0, y1, z0 );
  glVertex3f( x0, y0, z0 );

  // right
  glVertex3f( x1, y0, z1 );
  glVertex3f( x1, y1, z1 );
  glVertex3f( x1, y1, z0 );
  glVertex3f( x1, y0, z0 );

  // left
  glVertex3f( x0, y0, z0 );
  glVertex3f( x0, y1, z0 );
  glVertex3f( x0, y1, z1 );
  glVertex3f( x0, y0, z1 );

  // top
  glVertex3f( x0, y1, z1 );
  glVertex3f( x0, y1, z0 );
  glVertex3f( x1, y1, z0 );
  glVertex3f( x1, y1, z1 );

  // bottom
  glVertex3f( x0, y0, z0 );
  glVertex3f( x0, y0, z1 );
  glVertex3f( x1, y0, z1 );
  glVertex3f( x1, y0, z0 );

  glEnd();
  glEnable( GL_CULL_FACE );
  glPopAttrib();
  glEndList();
  return true;
}

void VObject::createDefaultPalette( const string & name )
{
  if( name.empty() )
  {
    const AObjectPalette *pal = 0;
    iterator i = begin();
    if( i != end() )
      pal = (*i)->palette();
    if( !pal || pal->refPalette()->name() == "B-W LINEAR" )
      AObject::createDefaultPalette( "semitransparent" );
    else
    {
      carto::rc_ptr<APalette> rpal = pal->refPalette();
      if( pal->isTransparent() )
      {
        AObject::createDefaultPalette( rpal->name() );
      }
      else
      {
        string pname = rpal->name() + "-semitransparent";
        carto::rc_ptr<APalette> apal = theAnatomist->palettes().find( pname );
        if( !apal )
        {
          int dx = rpal->getSizeX(), x;
          apal.reset( new APalette( pname, dx ) );
          apal->copyHeaderFrom( rpal->header() );
          for( x=0; x<dx; ++x )
          {
            const AimsRGBA & rgb = rpal->at(x);
            AimsRGBA & xrgb = (*apal)(x);
            xrgb.red() = rgb.red();
            xrgb.green() = rgb.green();
            xrgb.blue() = rgb.blue();
            xrgb.alpha() = (unsigned char) (
              sqrt( (double)( aims::sqr( rgb.red() )
                    + aims::sqr( rgb.green() ) + aims::sqr( rgb.blue() ) ) )
              / sqrt(3.) );
          }
          theAnatomist->palettes().push_back( apal );
        }
        AObject::createDefaultPalette( pname );
      }
    }
  }
  else
    AObject::createDefaultPalette( name );
  palette()->create( 512 );
  palette()->fill();
}


void VObject::adjustPalette()
{
  AObjectPalette *pal = palette();
  AObject *vol = *begin();
  if( vol->type() == VOLUME && !dynamic_cast<AVolume<AimsRGB> *>( vol )
    && !dynamic_cast<AVolume<AimsRGBA> *>( vol ) )
  {
    const AObjectPalette  *pal2 = vol->getOrCreatePalette();
    pal->setMax1( pal2->max1() );
    pal->setMin1( pal->max1() * 0.25 );
  }
}


AObjectPalette* VObject::palette()
{
  return AObject::palette();
}

const AObjectPalette* VObject::palette() const
{
  return AObject::palette();
}

void VObject::setPalette( const AObjectPalette & pal )
{
  AObject::setPalette( pal );
  glSetTexImageChanged( true, 2 );
}

Material & VObject::GetMaterial()
{
  return AObject::GetMaterial();
}

const Material & VObject::material() const
{
  return AObject::material();
}

const Material* VObject::glMaterial() const
{
  return &material();
}

void VObject::SetMaterial( const Material & mat )
{
  AObject::SetMaterial( mat );
}

bool VObject::isTransparent() const
{
  return true;
}

void VObject::updateObjectUniforms(QOpenGLShaderProgram* shader)
{
  if( !shader)
    return;

  shader->setUniformValue("u_bmin", d->bmin[0], d->bmin[1], d->bmin[2]);
  shader->setUniformValue("u_bmax", d->bmax[0], d->bmax[1], d->bmax[2]);
  // shader->setUniformValue("u_volumeMax", d->volumeMax);
  // shader->setUniformValue("u_volumeMin", d->volumeMin);
  shader->setUniformValue( "u_colorVolume", d->colorVolume ? 1 : 0 );

  const AObjectPalette *objpal = getOrCreatePalette();
  float pmin = objpal ? (float)objpal->min1() : 0.0f;
  float pmax = objpal ? (float)objpal->max1() : 1.0f;
  if( objpal->zeroCenteredAxis1() )
  {
    pmax = std::max( std::abs(pmin), std::abs(pmax) );
    pmin = - pmax;
  }
  shader->setUniformValue("u_volumeMax",
                          float( objpal->absValue1( glAPI(), pmax ) ) );
  shader->setUniformValue("u_volumeMin",
                          float( objpal->absValue1( glAPI(), pmin ) ) );
  shader->setUniformValue("u_paletteMin", 0.f);
  shader->setUniformValue("u_paletteMax", 1.f);
  // rendering options
  shader->setUniformValue( "u_renderMode", int( d->renderMode ) );
  shader->setUniformValue( "u_stepFactor", d->samplingStep );
  shader->setUniformValue( "u_opacityScale", d->opacityScale );
  shader->setUniformValue( "u_shading", d->shading ? 1 : 0 );
  shader->setUniformValue( "u_shadingStrength", d->shadingStrength );
  // shader->setUniformValue("u_paletteMin", pmin);
  // shader->setUniformValue("u_paletteMax", pmax);
}

bool VObject::renderingIsObserverDependent() const
{
  return true;
}

void VObject::glSetChanged( glPart p, bool x ) const
{
  GLComponent::glSetChanged( p, x );
  if( x )
    obsSetChanged( p );
}

void VObject::glSetTexImageChanged( bool x, unsigned tex ) const
{
  GLComponent::glSetTexImageChanged( x, tex );
  if( x )
    obsSetChanged( glTEXIMAGE_NUM + tex * 2 );
}

void VObject::glSetTexEnvChanged( bool x, unsigned tex ) const
{
  GLComponent::glSetTexEnvChanged( x, tex );
  if( x )
    obsSetChanged( glTEXENV_NUM + tex * 2 );
}

void VObject::update( const Observable* observable, void* arg )
{
  ObjectVector::update( observable, arg );
  const AObject *o = dynamic_cast<const AObject *>( observable );
  if( o && o == d->object )
  {
    if( d->colorVolume && o->obsHasChanged( GLComponent::glTEXIMAGE ) )
      glSetTexImageChanged( true, 0 );

    if( o->obsHasChanged( GLComponent::glBODY ) )
    {
      glSetChanged( GLComponent::glBODY, true );
      glSetTexImageChanged( true, 0 );
      glSetTexImageChanged( true, 1 );
    }
  }
}

std::string VObject::glVertexShaderTemplate() const
{
  return "volume.vs.glsl";
}

std::string VObject::glFragmentShaderTemplate() const
{
  return "volume.fs.glsl";
}


bool VObject::checkObject() const
{
  if( !d->object )
    return false;

  vector<float> bbmin, bbmax;
  if( !d->object->boundingBox( bbmin, bbmax ) )
    return false;

  d->bmin = Point3df( bbmin[0], bbmin[1], bbmin[2] );
  d->bmax = Point3df( bbmax[0], bbmax[1], bbmax[2] );
  return true;
}

string VObject::viewStateID( glPart part, const ViewState & state ) const
{
  // cout << "VObject::viewStateID " << part << ", smode: " << state.selectRenderMode << endl;
  string	s;
  vector<float>	timedims = state.timedims;
  if( part == glMATERIAL )
    return s;

  unsigned i, n = timedims.size();

  if( state.selectRenderMode != ViewState::glSELECTRENDER_NONE )
  {
    if( part == part == glPALETTE )
      return s;
    s.resize( sizeof(float) * ( n + 1 ) + sizeof( glSelectRenderMode ) );
    (float &) s[0] = n;
    for( i=0; i<n; ++i )
      (float &) s[sizeof(float) * ( i + 1 )] = timedims[i];
    (glSelectRenderMode &) s[sizeof(float) * ( n + 1 )]
      = state.selectRenderMode;
    return s;
  }

  s.resize( sizeof(float) * ( n + 1 ) );
  (float &) s[0] = n;
  for( i=0; i<n; ++i )
    (float &) s[sizeof(float) * ( i + 1 )] = timedims[i];
  return s;
}


// ---------------------------------------------------------------------------
// Rendering options (edited in VolumeRenderingWindow)
// ---------------------------------------------------------------------------

VObject::RenderMode VObject::renderMode() const
{
  return d->renderMode;
}


void VObject::setRenderMode( RenderMode mode )
{
  if( mode == d->renderMode )
    return;
  d->renderMode = mode;
  // uniforms are read at drawing time: nothing to rebuild, only a redraw
  setChanged();
}


float VObject::samplingStep() const
{
  return d->samplingStep;
}


void VObject::setSamplingStep( float step )
{
  step = std::clamp( step, 0.05f, 4.f );   // same bounds as the shader
  if( step == d->samplingStep )
    return;
  d->samplingStep = step;
  setChanged();
}


float VObject::opacityScale() const
{
  return d->opacityScale;
}


void VObject::setOpacityScale( float scale )
{
  scale = std::clamp( scale, 0.f, 2.f );
  if( scale == d->opacityScale )
    return;
  d->opacityScale = scale;
  setChanged();
}


bool VObject::shading() const
{
  return d->shading;
}


void VObject::setShading( bool enabled )
{
  if( enabled == d->shading )
    return;
  d->shading = enabled;
  setChanged();
}


float VObject::shadingStrength() const
{
  return d->shadingStrength;
}


void VObject::setShadingStrength( float strength )
{
  strength = std::clamp( strength, 0.f, 1.f );
  if( strength == d->shadingStrength )
    return;
  d->shadingStrength = strength;
  setChanged();
}


VObject::Interpolation VObject::interpolation() const
{
  return d->interpolation;
}


void VObject::setInterpolation( Interpolation interp )
{
  if( interp == d->interpolation )
    return;
  d->interpolation = interp;
  // the filter is a texture parameter, set when the textures are built:
  // rebuild the volume (tex 0) and palette (tex 2) textures
  glSetTexImageChanged( true, 0 );
  glSetTexImageChanged( true, 2 );
  setChanged();
}


void VObject::volumeRenderingProperties( const set<AObject *> & objects )
{
  set<VObject *> vobjs;
  for( AObject *o : objects )
    if( VObject *vo = dynamic_cast<VObject *>( o ) )
      vobjs.insert( vo );
  if( vobjs.empty() )
    return;
  // the window deletes itself when closed, or when its objects are deleted
  ( new VolumeRenderingWindow( vobjs ) )->show();
}
