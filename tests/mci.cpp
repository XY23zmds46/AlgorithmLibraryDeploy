#include <sequence.h>
#include <iostream>
#include <string>
int main()
{
	const std::string s="baba";
	auto it=MCI(s.begin(),s.end());
	std::cout<<it-s.begin()<<' '<<std::string(it,s.end())
		<<std::string(s.begin(),it)<<'\n';
}
