#pragma once
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
class Compiler
{
	fs::path source,dir;
	std::string input;
	Names tried;
	static std::string quote(const fs::path &path) {return "\""+fs::absolute(path).string()+"\"";}
	enum Step {Syntax,Trace,Assemble,Object,Link};
	bool compile(Step step,bool quiet)
	{
		auto target=quote(dir/(step==Trace?"trace.s":step==Link||step==Assemble?"unit.exe":"unit.o"));
		auto source_file=step==Assemble?quote(dir/"trace.s"):input;
		auto mode=step==Trace?"-S":step==Syntax?"-fsyntax-only":step==Object?"-c":"-g0";
		int saved=-1;
		if(quiet)
		{
			std::cerr.flush();
			int sink=_open((dir/"errors.txt").string().c_str(),_O_WRONLY|_O_CREAT|_O_TRUNC,_S_IREAD|_S_IWRITE);
			if(sink>=0)
			{
				saved=_dup(2);
				if(saved>=0) _dup2(sink,2);
				_close(sink);
			}
		}
		auto status=_spawnlp(_P_WAIT,"g++","g++","-std=c++20","-O0",step==Trace?"-g1":"-g0","-w","-fmax-errors=12","-fdiagnostics-plain-output",
			mode,source_file.c_str(),"-o",target.c_str(),(char*)nullptr);
		if(saved>=0) _dup2(saved,2),_close(saved);
		if(status<0) throw std::runtime_error("Cannot launch g++.");
		return !status;
	}
public:
	Compiler(const fs::path &path):source(path),dir(path.string()+".work"),input(quote(path))
	{
		if(!fs::create_directory(dir)) throw std::runtime_error("Temporary directory already exists.");
	}
	~Compiler()
	{
		std::error_code ec;
		fs::remove(dir/"trace.s",ec);
		fs::remove(dir/"errors.txt",ec);
		fs::remove(dir/"unit.o",ec);
		fs::remove(dir/"unit.exe",ec);
		fs::remove(dir,ec);
	}
	void write(const std::string &code)
	{
		std::ofstream file(source,std::ios::binary);
		file<<code;
		file.close();
		if(!file) throw std::runtime_error("Cannot write output.");
	}
	bool fresh(const std::string &code) {return tried.insert(code).second;}
	void check()
	{
		if(!compile(Syntax,false)) throw std::runtime_error("Compilation failed.");
	}
	bool standalone() {return compile(Assemble,true);}
	bool verify(bool link) {return compile(link?Link:Object,true);}
	Names diagnostics() const
	{
		Names names;
		std::ifstream file(dir/"errors.txt");
		std::string line;
		while(std::getline(file,line)) collect(line,names);
		return names;
	}
	std::unordered_set <int> trace()
	{
		std::unordered_set <int> files,lines;
		if(!compile(Trace,false)) throw std::runtime_error("Cannot compile the unpruned source.");
		std::ifstream file(dir/"trace.s");
		std::string s;
		while(std::getline(file,s))
		{
			int id,line;
			if(s.starts_with("\t.file ")&&s.find(source.filename().string())!=std::string::npos&&
				std::sscanf(s.c_str()," .file %d",&id)==1) files.insert(id);
			if(s.starts_with("\t.loc ")&&std::sscanf(s.c_str(),"\t.loc %d %d",&id,&line)==2&&files.contains(id)) lines.insert(line);
		}
		return lines;
	}
};

class Pruner
{
	enum Kind {Root,Scope,Function,Prototype,Plain};
	struct Block
	{
		Kind kind;
		std::size_t first,last,parent;
		std::string name;
		bool live,keep;
	};
	const std::vector <Line> &lines;
	const std::unordered_set <int> &used;
	std::size_t width;
	bool preserve;
	Names required;
	std::unordered_set <std::size_t> restored;
	std::vector <Block> blocks;
	std::unordered_map <std::size_t,Names> called;
	static std::string trim(const std::string &s)
	{
		auto first=s.find_first_not_of(" \t");
		return first==std::string::npos?"":s.substr(first,s.find_last_not_of(" \t")-first+1);
	}
	static std::string identifier(const std::string &s,std::size_t pos)
	{
		while(pos&&!word(s[pos-1])) --pos;
		auto end=pos;
		while(pos&&word(s[pos-1])) --pos;
		return s.substr(pos,end-pos);
	}
	void parse(std::size_t begin,std::size_t end,std::size_t parent)
	{
		for(auto i=begin;i<end;)
		{
			auto first=i;
			auto s=trim(lines[i].text);
			if(!lines[i].library||s.empty()||s[0]=='#'||s.ends_with(':'))
			{
				blocks.push_back({Plain,i,i,parent,{},false,false});
				++i;
				continue;
			}
			if((s.starts_with("template ")||s.starts_with("template<"))&&!s.ends_with(';'))
			{
				int depth=0;
				do
				{
					depth+=std::count(s.begin(),s.end(),'<')-std::count(s.begin(),s.end(),'>');
					if(depth<=0||i+1==end||!lines[i+1].library) break;
					s=trim(lines[++i].text);
				}
				while(true);
				if(i+1<end&&lines[i+1].library&&s.ends_with('>')) s=trim(lines[++i].text);
			}
			auto decl=i;
			bool scope=s.starts_with("class ")||s.starts_with("struct ")||s.starts_with("namespace ");
			auto pos=s.find('(');
			bool function=!scope&&pos!=std::string::npos&&!s.starts_with("using ")&&!s.starts_with("static_assert")&&
				(s.find('=')>pos||s.find("operator")<pos);
			if(function)
				while(i+1<end&&lines[i+1].library&&!s.ends_with(';')&&!s.ends_with('}')&&trim(lines[i+1].text)!="{")
					s+=trim(lines[++i].text);
			auto last=i;
			bool body=i+1<end&&trim(lines[i+1].text)=="{";
			if(body)
			{
				auto prefix=lines[i+1].text.substr(0,lines[i+1].text.find('{'));
				last=i+2;
				while(last<end&&lines[last].header==lines[first].header&&lines[last].text!=prefix+"}"&&lines[last].text!=prefix+"};") ++last;
				if(last==end||lines[last].header!=lines[first].header)
				{
					blocks.push_back({Plain,first,last-1,parent,{},false,false});
					i=last;
					continue;
				}
			}
			std::string name;
			Kind kind=Plain;
			if(scope&&body)
			{
				kind=Scope;
				auto start=s.find(' ')+1;
				name=s.substr(start,s.find_first_not_of("_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789",start)-start);
			}
			else if(function)
			{
				kind=body||s.ends_with('}')?Function:Prototype;
				auto op=s.find("operator");
				if(op<pos)
				{
					name=s.substr(op,pos-op);
					name.erase(std::remove_if(name.begin(),name.end(),[](char c){return c==' '||c=='\t';}),name.end());
				}
				else
				{
					auto stop=pos;
					if(stop&&s[stop-1]=='>')
					{
						int depth=1;
						--stop;
						while(stop&&depth)
						{
							--stop;
							if(s[stop]=='<') --depth;
							if(s[stop]=='>') ++depth;
						}
					}
					name=identifier(s,stop);
				}
			}
			else if(s.starts_with("template ")&&s.find("> struct ")!=std::string::npos)
			{
				kind=Prototype;
				auto start=s.find("> struct ")+9;
				name=s.substr(start,s.find_first_of(" <;:{",start)-start);
			}
			else if(!parent&&s.starts_with("inline bool ")&&s.find('[')<s.find('=')&&pos==std::string::npos)
			{
				kind=Prototype;
				name=identifier(s,s.find('['));
			}
			else if(scope&&s.ends_with(';')&&s.find('{')==std::string::npos)
			{
				kind=Prototype;
				name=identifier(s,s.size());
			}
			bool live=false;
			if(kind==Function||kind==Scope)
				for(auto j=decl;j<=last;++j)
					if(used.contains(j+1)) {live=true;break;}
			if(live&&kind==Function) called[parent].insert(name);
			if(kind==Prototype&&function&&!parent&&first==decl&&!s.starts_with("extern ")&&
				s.find("operator")==std::string::npos) kind=Plain;
			if(kind==Function&&(s.find("virtual ")!=std::string::npos||s.find(" override")!=std::string::npos||
				s.find("~"+name+"(")!=std::string::npos)) live=true;
			if(kind==Prototype&&(s.find("=delete")!=std::string::npos||s.find("=default")!=std::string::npos||
				s.find("= delete")!=std::string::npos||s.find("= default")!=std::string::npos||
				s.find("virtual ")!=std::string::npos)) kind=Plain;
			auto id=blocks.size();
			blocks.push_back({kind,first,last,parent,name,live,false});
			if(kind==Scope) parse(i+2,last,id);
			i=last+1;
		}
	}
	void retain(Block &block,Names &names)
	{
		block.keep=true;
		auto end=block.last;
		if(block.kind==Scope)
		{
			end=block.first;
			while(end<block.last&&trim(lines[end].text)!="{") ++end;
		}
		for(auto i=block.first;i<=end;++i)
			if(!lines[i].library||!trim(lines[i].text).starts_with("#")||trim(lines[i].text).starts_with("#define "))
				collect(lines[i].text,names);
		if(block.kind==Scope) names.insert(block.name);
	}
	static bool needs(const std::string &s,const Names &names)
	{
		static const std::unordered_map <std::string,std::vector<std::string>> symbols={
			{"algorithm",{"sort","min","max","fill","fill_n","copy","copy_n","reverse","lower_bound","upper_bound","swap","equal"}},
			{"atomic",{"atomic"}},{"bit",{"bit_width"}},{"cmath",{"log","abs","isfinite","sqrt","pow","ceil","floor"}},
			{"cstdint",{"uintptr_t","uint64_t","uint32_t"}},{"cstddef",{"size_t","ptrdiff_t","nullptr_t"}},
			{"cstdio",{"FILE","EOF","printf","sprintf","fopen","fprintf","stdin","stdout","stderr","getc","fputc"}},
			{"cstring",{"strlen","memcpy","memset","memcmp"}},{"climits",{"UINT_MAX","INT_MAX","LLONG_MAX"}},
			{"deque",{"deque"}},{"iostream",{"cin","cout","cerr","ostream","istream"}},
			{"iterator",{"iterator_traits","forward_iterator_tag","random_access_iterator_tag","back_inserter","random_access_iterator","reverse_iterator"}},
			{"limits",{"numeric_limits"}},{"map",{"map"}},{"numeric",{"iota","midpoint","accumulate"}},
			{"memory",{"shared_ptr","weak_ptr","unique_ptr","make_unique","make_unique_for_overwrite","make_shared"}},
			{"mutex",{"mutex","lock_guard","unique_lock","scoped_lock"}},{"queue",{"queue","priority_queue"}},
			{"set",{"set"}},{"shared_mutex",{"shared_mutex","shared_lock"}},{"stack",{"stack"}},
			{"stdexcept",{"invalid_argument","runtime_error","out_of_range","logic_error","overflow_error","domain_error","length_error"}},
			{"type_traits",{"is_same_v","is_void_v","is_integral_v","is_pointer_v","is_floating_point_v","enable_if_t","void_t","false_type","make_unsigned_t","common_type_t"}},
			{"unordered_map",{"unordered_map"}},{"utility",{"pair","forward","move","make_pair","declval","swap"}},
			{"vector",{"vector"}},{"initializer_list",{"initializer_list"}}
		};
		auto it=symbols.find(s);
		if(it==symbols.end()) return true;
		for(const auto &name:it->second)
			if(names.contains(name)) return true;
		return false;
	}
	void append(std::string &result,std::string s) const
	{
		if(s.empty()) return;
		if(s[0]!='#'&&s.find_first_of("\"'\\")==std::string::npos&&s.find("//")==std::string::npos)
			while(s.size()>width)
			{
				auto pos=s.rfind(' ',width);
				if(pos==std::string::npos) pos=s.find(' ');
				if(pos==std::string::npos) break;
				result+=s.substr(0,pos)+'\n';
				s.erase(0,pos+1);
			}
		result+=s+'\n';
	}
public:
	Pruner(const std::vector <Line> &source,const std::unordered_set <int> &live,std::size_t limit,bool reset):lines(source),used(live),width(limit),preserve(reset)
	{
		blocks.push_back({Root,0,0,0,{},true,true});
		parse(0,lines.size(),0);
		bool probe=false;
		for(const auto &line:lines)
		{
			auto &s=line.text;
			if(s.find("requires")!=std::string::npos||s.find("decltype")!=std::string::npos||
				s.find("noexcept(")!=std::string::npos) probe=true;
			if(probe) collect(s,required);
			if(s.find(';')!=std::string::npos) probe=false;
		}
	}
	bool recover(const Names &errors)
	{
		auto count=restored.size();
		for(std::size_t i=1;i<blocks.size();++i)
			if(!blocks[i].keep&&errors.contains(blocks[i].name))
				for(auto j=i;j;j=blocks[j].parent) restored.insert(j);
		return count!=restored.size();
	}
	std::string render(int mode)
	{
		Names names,definitions;
		for(auto &b:blocks)
			b.keep=b.kind==Root;
		bool changed=true;
		while(changed)
		{
			changed=false;
			for(std::size_t i=1;i<blocks.size();++i)
			{
				auto &b=blocks[i];
				if(b.keep||!blocks[b.parent].keep) continue;
				bool referenced=names.contains(b.name);
				if(!b.live&&!restored.contains(i))
				{
					if(b.kind==Function)
					{
						bool op=b.name.starts_with("operator");
						if(!referenced&&!(mode>=2&&op)&&!(mode==3&&b.parent)) continue;
						if(!mode&&called[b.parent].contains(b.name)&&!required.contains(b.name))
						{
							auto &first=lines[b.first].text;
							auto &next=lines[std::min(b.first+1,b.last)].text;
							if(first.find("constexpr")==std::string::npos&&next.find("constexpr")==std::string::npos&&
								first.find("consteval")==std::string::npos&&next.find("consteval")==std::string::npos&&
								first.find("template")==std::string::npos) continue;
						}
					}
					if(b.kind==Scope&&!referenced) continue;
					if(b.kind==Prototype&&!referenced&&!definitions.contains(b.name)&&
						!(mode>=2&&b.name.starts_with("operator"))&&mode!=3) continue;
				}
				retain(b,names);
				if(b.kind==Function) definitions.insert(b.name);
				changed=true;
			}
		}
		std::vector <bool> skip(lines.size()),inside(lines.size());
		for(auto &b:blocks)
			if(!b.keep) std::fill(skip.begin()+b.first,skip.begin()+b.last+1,true);
			else if(b.kind==Function) std::fill(inside.begin()+b.first,inside.begin()+b.last+1,true);
		std::string result;
		Names seen;
		std::vector <bool> guards;
		bool reset=false;
		Names user;
		for(const auto &line:lines)
			if(!line.library) collect(line.text,user);
		int hidden=0;
		bool conditional=false;
		for(const auto &id:user)
			if(id.starts_with("CUSTOM_")) conditional=true;
		for(const auto &line:lines)
			if(!line.library&&(trim(line.text).starts_with("#if")||trim(line.text).starts_with("#undef"))) conditional=true;
		for(std::size_t i=0;i<lines.size();++i)
		{
			if(skip[i]) continue;
			if(!lines[i].library)
			{
				if(trim(lines[i].text).starts_with("#include <")&&lines[i].text.ends_with('>'))
				{
					auto include=trim(lines[i].text);
					seen.insert(include.substr(10,include.size()-11));
				}
				if(reset) result+="#line "+std::to_string(lines[i].number)+'\n';
				reset=false;
				result+=lines[i].text+'\n';
				continue;
			}
			reset=preserve;
			auto s=trim(lines[i].text);
			if(mode<1&&!inside[i]&&!conditional)
			{
				if(!hidden&&s.starts_with("#include <")&&s.ends_with('>'))
				{
					auto header=s.substr(10,s.size()-11);
					if(!seen.insert(header).second||!needs(header,names)) continue;
				}
				if(s.starts_with("#if"))
				{
					bool guard=s.starts_with("#ifndef CUSTOM_");
					bool unused=s=="#ifndef floating_eps"&&!names.contains("floating_eps");
					if(s.starts_with("#ifdef "))
					{
						auto flag=s.substr(7);
						if(flag=="unlock_fastio"||flag=="erase_edge_enable"||flag=="inDegree_counter"||flag=="outDegree_counter")
							unused=!user.contains(flag);
					}
					if(hidden||unused||(guard&&!seen.insert(s).second)) ++hidden;
					guards.push_back(guard);
					if(guard||hidden) continue;
				}
				if(s=="#endif"&&!guards.empty())
				{
					bool guard=guards.back();
					guards.pop_back();
					if(hidden) {--hidden;continue;}
					if(guard) continue;
				}
				if(s.starts_with("#define CUSTOM_")) continue;
				if(s=="#define floating_eps 1e-5"&&!seen.insert(s).second) continue;
			}
			if(hidden) continue;
			if(width) append(result,std::move(s));
			else result+=lines[i].text+'\n';
		}
		return result;
	}
};

