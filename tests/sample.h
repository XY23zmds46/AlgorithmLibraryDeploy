#ifndef CUSTOM_DEPLOY_SAMPLE_H
#define CUSTOM_DEPLOY_SAMPLE_H
class UnusedType
{
public:
	int unused_method() const {return 13;}
};
class Sample
{
	static int twice(int x) {return 2*x;}
public:
	int evaluate(int x) const
	{
		struct Local
		{
			int unused_inside() const {return 12;}
		};

		if(x<0) return -1;
		return twice(x)+1;
	}
	int evaluate(double x) const {return 0;}
	int unused_member() const {return 23;}
};
inline int unused_function() {return 10;}
#endif
