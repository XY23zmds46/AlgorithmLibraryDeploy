#include <dependencies.h>
int main()
{
	static_assert(tag(0)==4);
	static_assert(COMBINE(com,bined)()==6);
	static_assert(supports_clear<Capability>());
	return state!=10||select_value(0)!=2||Number()+4!=9;
}
