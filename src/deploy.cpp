#include <algorithm>
#include <charconv>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdio>
#include <process.h>
#include <regex>
#include <stdexcept>
#include <sstream>
#include <string>
#include <unordered_set>
#include <unordered_map>
#include <vector>
namespace fs=std::filesystem;
using Names=std::unordered_set<std::string>;
std::string read_file(const fs::path &path)
{
	std::ifstream file(path,std::ios::binary);
	if(!file) throw std::runtime_error("Cannot read "+path.string());
	std::string s((std::istreambuf_iterator<char>(file)),{});
	if(s.starts_with("\xef\xbb\xbf")) s.erase(0,3);
	return s;
}
bool word(char c) {return std::isalnum((unsigned char)c)||c=='_';}
void collect(const std::string &s,Names &names)
{
	for(std::size_t i=0;i<s.size();)
	{
		if(!word(s[i])) {++i;continue;}
		std::size_t start=i;
		while(i<s.size()&&word(s[i])) ++i;
		names.insert(s.substr(start,i-start));
	}
}
struct Scanner
{
	std::string close;
	bool continued=false;
	bool scan(const std::string &line)
	{
		bool normal=close.empty()&&!continued;
		bool comment=close=="\n";
		if(comment) close.clear();
		continued=line.ends_with('\\');
		for(std::size_t i=0;!comment&&i<line.size();)
		{
			if(!close.empty())
			{
				auto p=line.find(close,i);
				if(p==std::string::npos) break;
				i=p+close.size();
				close.clear();
			}
			else if(!line.compare(i,2,"//")) comment=true;
			else if(!line.compare(i,2,"/*")) close="*/",i+=2;
			else if(!line.compare(i,2,"R\""))
			{
				auto p=line.find('(',i+2);
				if(p==std::string::npos||p-i>18) break;
				close=")"+line.substr(i+2,p-i-2)+"\"";
				i=p+1;
			}
			else if(line[i]=='"'||line[i]=='\'')
			{
				char quote=line[i++];
				while(i<line.size())
					if(line[i]=='\\') i+=2;
					else if(line[i++]==quote) break;
			}
			else ++i;
		}
		if(comment&&continued) close="\n";
		return normal;
	}
};
struct Line
{
	std::string text;
	bool library;
	std::size_t number,header;
};
constexpr char default_root[]="D:/CustomCodingFile";
class Deployment
{
	std::vector <fs::path> roots;
	std::vector <Line> source;
	Names active;
	std::size_t headers=0;
	fs::path locate(const fs::path &file) const
	{
		if(!file.has_parent_path()&&file.extension()==".h")
			for(const auto &root:roots)
			{
				auto path=root/file;
				if(fs::is_regular_file(path)) return path;
			}
		return {};
	}
	void expand(const fs::path &path,bool library)
	{
		static const std::regex include(R"inc(^\s*#\s*include\s*(?:<([^>]+)>|"([^"]+)")\s*(?://.*)?$)inc");
		std::istringstream input(read_file(path));
		std::vector <std::string> lines;
		std::string line;
		while(std::getline(input,line))
		{
			if(line.ends_with('\r')) line.pop_back();
			lines.push_back(line);
		}
		auto header=library?++headers:0;
		Scanner scan;
		for(std::size_t i=0;i<lines.size();++i)
		{
			auto &s=lines[i];
			std::smatch m;
			if(scan.scan(s)&&std::regex_match(s,m,include))
			{
				fs::path file=m[1].matched?m[1].str():m[2].str();
				if(file.parent_path()=="code") file=file.filename();
				if(auto header_path=locate(file);!header_path.empty())
				{
					if(!active.insert(file.string()).second) throw std::runtime_error("Cyclic header "+file.string());
					expand(header_path,true);
					active.erase(file.string());
					continue;
				}
			}
			source.push_back({s,library,library?0:i+1,header});
		}
	}
public:
	Deployment(std::vector <fs::path> paths):roots(std::move(paths))
	{
		roots.emplace_back(default_root);
	}
	std::vector <Line> run(const fs::path &input)
	{
		expand(input,false);
		return std::move(source);
	}
};
std::string flatten(const std::vector <Line> &source,bool preserve)
{
	std::string result;
	bool reset=false;
	for(const auto &line:source)
	{
		if(reset&&!line.library) result+="#line "+std::to_string(line.number)+'\n';
		result+=line.text+'\n';
		reset=preserve&&line.library;
	}
	return result;
}
#include "prune.h"
void print_help(const char *program)
{
	std::cout<<"This tool combines a C++ source file and the library code it uses into one file.\n";
	std::cout<<"Created by FJP.\n";
	std::cout<<"Usage: "<<program<<" -i <file> -o <file> [options]\n";
	std::cout<<"Options:\n";
	std::cout<<"  --help                   Display this information.\n";
	std::cout<<"  -i <file>                Read the C++ source from <file>.\n";
	std::cout<<"  -o <file>                Write the result to a different file.\n";
	std::cout<<"  --root <dir>             Add a library directory. Repeat to search directories\n";
	std::cout<<"                           in command-line order. The first matching header wins.\n";
	std::cout<<"                           Always search "<<default_root<<" last.\n";
	std::cout<<"  --width <num>            Compact library code to a target width of <num> columns\n";
	std::cout<<"                           (positive integer). Some lines may exceed this width.\n";
	std::cout<<"  --full                   Keep all included headers in full and ignore --width.\n";
	std::cout<<"\nLibrary headers:\n";
	std::cout<<"  Use #include <sequence.h> or #include \"sequence.h\".\n";
	std::cout<<"  Matching headers are expanded recursively. No special comments are needed.\n";
	std::cout<<"\nDefault behavior:\n";
	std::cout<<"  Remove unused functions, overloads, members and classes. Keep complete\n";
	std::cout<<"  function bodies and preserve the original formatting unless --width is set.\n";
	std::cout<<"  Check compilation and, when the original links on its own, linking too.\n";
	std::cout<<"  Verification requires MinGW g++ with C++20 support on PATH and does not\n";
	std::cout<<"  run your program.\n";
	std::cout<<"\nExamples:\n";
	std::cout<<"  deploy -i examples/mci.cpp -o submission.cpp\n";
	std::cout<<"  deploy -i main.cpp -o submission.cpp --root local --root shared --width 100\n";
	std::cout<<"  deploy -i main.cpp -o expanded.cpp --full\n";
}
int main(int argc,char **argv)
{
	fs::path input,output,temp;
	std::vector <fs::path> roots;
	std::size_t width=0;
	bool full=false;
	try
	{
		for(int i=1;i<argc;++i)
		{
			std::string option=argv[i];
			if(option=="--help")
			{
				print_help(argv[0]);
				return 0;
			}
			if(option=="--full") {full=true;continue;}
			if(++i>=argc) throw std::invalid_argument("Missing value for "+option);
			std::string arg=argv[i];
			if(option=="-i") input=arg;
			else if(option=="-o") output=arg;
			else if(option=="--root")
			{
				if(!fs::is_directory(arg)) throw std::invalid_argument("Library directory missing: "+arg);
				roots.emplace_back(arg);
			}
			else if(option=="--width")
			{
				auto end=arg.data()+arg.size();
				auto [p,ec]=std::from_chars(arg.data(),end,width);
				if(ec!=std::errc()||p!=end||!width) throw std::invalid_argument("Invalid width.");
			}
			else throw std::invalid_argument("Unknown option "+option);
		}
		if(input.empty()||output.empty()) throw std::invalid_argument("Use -i source.cpp -o result.cpp.");
		if(fs::exists(output)&&fs::equivalent(input,output)) throw std::invalid_argument("Input and output must differ.");
		temp=output.string()+"."+std::to_string(_getpid())+".tmp.cpp";
		if(fs::exists(temp)) {temp.clear();throw std::runtime_error("Temporary file already exists.");}
		auto source=Deployment(std::move(roots)).run(input);
		bool preserve=false;
		for(const auto &line:source)
			if(!line.library&&(line.text.find("assert")!=std::string::npos||line.text.find("__LINE__")!=std::string::npos||
				line.text.find("source_location")!=std::string::npos)) preserve=true;
		auto original=flatten(source,preserve);
		Compiler compiler(temp);
		compiler.write(original);
		if(!full&&std::any_of(source.begin(),source.end(),[](const Line &line){return line.library;}))
		{
			if(preserve) compiler.write(flatten(source,false));
			auto used=compiler.trace();
			bool link=compiler.standalone();
			Pruner pruner(source,used,width,preserve);
			bool accepted=false;
			for(int mode=0;mode<4&&!accepted;++mode)
				for(int attempt=0;attempt<3;++attempt)
				{
					auto result=pruner.render(mode);
					if(result.empty()||!compiler.fresh(result)) break;
					compiler.write(result);
					if(compiler.verify(link))
					{
						accepted=true;
						break;
					}
					if(!pruner.recover(compiler.diagnostics())) break;
				}
			if(!accepted)
			{
				std::cerr<<"Keeping full headers because pruned versions failed compilation or linking.\n";
				compiler.write(original);
				if(!compiler.verify(link)) throw std::runtime_error("Cannot verify the expanded source.");
			}
		}
		else compiler.check();
		fs::rename(temp,output);
		std::cout<<fs::file_size(output)<<" bytes\n";
		return 0;
	}
	catch(const std::exception &e)
	{
		std::error_code ec;
		if(!temp.empty()) fs::remove(temp,ec);
		std::cerr<<e.what()<<'\n';
		return 1;
	}
}
