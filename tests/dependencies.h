#ifndef CUSTOM_DEPENDENCIES_H
#define CUSTOM_DEPENDENCIES_H
inline int state=0;
struct Register
{
	Register() {state=7;}
};
inline Register registration;
struct Increment
{
	Increment(int n) {state+=n;}
};
inline Increment increment(3);
#define COMBINE(a,b) a##b
constexpr int combined() {return 6;}
inline int select_value(double) {return 1;}
inline int select_value(int) {return 2;}
template <typename T>
constexpr int tag(T) {return 3;}
template <>
constexpr int tag<int>(int) {return 4;}
struct Capability
{
	void clear() {}
	void unused_method() {}
};
template <typename T>
constexpr bool supports_clear()
{
	return requires(T x){x.clear();};
}
class Number
{
	int value=5;
	friend int operator +(Number,int);
};
inline int operator +(Number n,int x) {return n.value+x;}
inline int unrelated() {return 10;}
#endif
