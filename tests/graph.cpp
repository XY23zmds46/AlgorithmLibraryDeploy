#define erase_edge_enable
#define inDegree_counter
#define outDegree_counter
#include "code/graph.h"
#include <cassert>
int main()
{
	graph <int> g(3);
	for(int i=0;i<3;++i)
	{
		g.add_edge(i,(i+1)%3,1);
		g.add_edge((i+1)%3,i,1);
	}
	auto extra=g.add_edge(0,0,1);
	g.erase_edge(extra);
	auto a=VBC(g),b=EBC(g,true);
	assert(a.size()==1&&a[0].size()==3);
	assert(b.size()==1&&b[0].size()==3);
}
