// CustomSageEngine (M1, the four-line plan): see DetMath.h.

#include "WWMath/DetMath.h"

namespace DetMath
{

bool g_coreMath = false;

void setCoreMath(bool on)
{
	g_coreMath = on;
}

} // namespace DetMath
