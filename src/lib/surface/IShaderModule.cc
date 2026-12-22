#include <anatomist/surface/IShaderModule.h>
#include <cartobase/object/object_d.h>


using namespace anatomist;
using namespace carto;
using namespace std;


INSTANTIATE_GENERIC_OBJECT_TYPE( ShaderParameter )
INSTANTIATE_GENERIC_OBJECT_TYPE( carto::rc_ptr<anatomist::IShaderModule> )
INSTANTIATE_GENERIC_OBJECT_TYPE( vector<rc_ptr<IShaderModule> > )
INSTANTIATE_GENERIC_OBJECT_TYPE( vector<ShaderParameter> )
