#include <anatomist/surface/blinnPhongIlluminationModel.h>
#include <anatomist/surface/glcomponent.h>
#include <anatomist/window3D/window3D.h>

using namespace anatomist;

BlinnPhongIlluminationModel::BlinnPhongIlluminationModel()
{
}

std::string BlinnPhongIlluminationModel::getUniformDeclarations() const 
{
  return R"(
// uniform vec3 u_lightDirection;
// uniform vec3 u_lightAmbient;
// uniform vec3 u_lightDiffuse;
// uniform vec3 u_lightSpecular;
// uniform float u_lightIntensity;
uniform vec3 u_viewPosition; 
// u_materialAmbient/Diffuse/Specular/Shininess and u_normalIsDirection are
// declared by main.fs.glsl and sent for every object by GLObjectUniforms
  )";
}

std::string BlinnPhongIlluminationModel::getFunctionImplementation() const
{
  return R"(
  struct BlinnPhongMaterial {
    vec4 ambient;
    vec4 diffuse;
    vec4 specular;
  };

BlinnPhongMaterial BlinnPhong(vec3 normal)
{
  vec3 lightDirection = normalize(v_directionLight);

  //Local viewer
  //vec3 viewVector = normalize(-v_eyeVertexPosition.xyz);
  //vec3 halfVector = normalize(lightDirection + viewVector);

  // Non local Viewer
  vec3 eyeDirection = vec3(0,0,1);
  vec3 halfVector = normalize(lightDirection + eyeDirection);

  float cos_theta;
  float cos_alpha;

  if(u_normalIsDirection)
  {
    // "normal" actually holds the line direction T: light the line as a
    // thin tube, using the tube normal that maximizes each term.
    vec3 T = normalize(normal);
    float LT = dot(lightDirection, T);
    float HT = dot(halfVector, T);
    cos_theta = sqrt(max(1.0 - LT * LT, 0.0));
    cos_alpha = pow(sqrt(max(1.0 - HT * HT, 0.0)), u_materialShininess);
  }
  else
  {
    cos_theta = abs(dot(normal, lightDirection));
    cos_alpha = pow(max(dot(normal, halfVector), 0.0), u_materialShininess);
  }

  BlinnPhongMaterial material;
  material.ambient = (gl_LightSource[0].ambient + gl_LightModel.ambient) * u_materialAmbient;
  material.diffuse = gl_LightSource[0].diffuse * cos_theta;
  material.specular = gl_LightSource[0].specular * cos_alpha * u_materialSpecular;

  return material; 
}
)";

}

std::string BlinnPhongIlluminationModel::getFunctionCall() const
{
  return R"(
    BlinnPhongMaterial blinnPhong = BlinnPhong(normal);
    vec3 ambientTerm = blinnPhong.ambient.rgb;
    vec3 diffuseTerm = color.rgb * blinnPhong.diffuse.rgb;
    vec3 specularTerm = blinnPhong.specular.rgb;
    color.rgb = ambientTerm + diffuseTerm + specularTerm;
  )";
}

void BlinnPhongIlluminationModel::setupObjectUniforms(QOpenGLShaderProgram& /*program*/, GLComponent& /*obj*/) const
{
  // nothing: the material is sent for every object by
  // GLObjectUniforms::updateMaterialUniforms()
}


void BlinnPhongIlluminationModel::setupSceneUniforms(QOpenGLShaderProgram& program, GLWidgetManager& scene) const
{
    // int lightDirectionLocation = program.uniformLocation("u_lightDirection");
    // program.setUniformValue(lightDirectionLocation, 0 /* value*/);

    // int lightAmbientLocation = program.uniformLocation("u_lightAmbient");
    // program.setUniformValue(lightAmbientLocation, 0 /* value*/);

    // int lightDiffuseLocation = program.uniformLocation("u_lightDiffuse");
    // program.setUniformValue(lightDiffuseLocation, 0 /* value*/);

    // int lightSpecularLocation = program.uniformLocation("u_lightSpecular");
    // program.setUniformValue(lightSpecularLocation, 0 /* value*/);

    // int viewPositionLocation = program.uniformLocation("u_viewPosition");
    // program.setUniformValue(viewPositionLocation, 0 /* value*/);
}

