# AlgorithmLibraryDeploy

[AlgorithmLibrary](https://github.com/XY23zmds46/AlgorithmLibrary) 的单文件部署工具。它把 C++ 源文件和用到的库头文件合并成一个 `.cpp` 文件，适用于在线评测和单文件提交。工具可独立构建，仓库自带测试样例。处理 AlgorithmLibrary 项目时，只需指定本地头文件目录。

## 快速开始

在 Windows 上使用支持 C++20 的 MinGW-w64 GCC，将 `g++` 加入 PATH。以下脚本需要 PowerShell 7.3 或更高版本。请在仓库根目录运行。

```powershell
pwsh -NoProfile -File ./build.ps1
./build/deploy.exe --help
./build/deploy.exe -i tests/sample.cpp -o build/submission.cpp --root tests
g++ -std=c++20 -O2 build/submission.cpp -o build/submission.exe
./build/submission.exe
```

样例成功时不打印内容，退出码为 0。工具只调用编译器检查生成结果，最后两条命令演示如何自行编译、运行。使用已编译的工具时，PATH 中仍需有 `g++`。

## 配合 AlgorithmLibrary 使用

若两个仓库在同一父目录，运行以下命令即可将 [最小循环移位示例](tests/mci.cpp) 和所需的库代码合并。

```powershell
./build/deploy.exe -i tests/mci.cpp -o build/answer.cpp --root ../AlgorithmLibrary/code
g++ -std=c++20 -O2 build/answer.cpp -o build/answer.exe
./build/answer.exe
```

程序输出 `1 abab`。处理自己的项目时，将 `tests/mci.cpp` 换成入口源文件。请提前创建输出目录，并使用与输入不同的文件名。成功时目标文件会被替换。

|参数|说明|
|---|---|
|`-i <file>`|输入 C++ 源文件，必填|
|`-o <file>`|输出文件，必填|
|`--root <dir>`|可重复指定，按传入顺序查找，采用第一个匹配的文件。最后查找内置目录 `D:/CustomCodingFile`|
|`--width <num>`|按正整数指定的目标列宽压缩库代码，个别行可能更长。默认保留原排版|
|`--full`|完整展开匹配的头文件，跳过裁剪和列宽压缩|
|`--help`|显示帮助|

## 展开和检查范围

- 支持 `#include <sequence.h>`、`#include "sequence.h"` 和 `#include "code/sequence.h"` 等写法。工具递归展开在搜索目录顶层找到的 `.h`，遇到循环包含会报错。未匹配的包含指令保留在输出中，请确认提交环境能找到剩余依赖。
- 默认模式结合 GCC 生成的调试行信息和源码分析裁剪未使用的函数、重载、成员和类型。若完整展开版可以独立链接，还会检查裁剪版的链接结果。候选版本检查失败时，工具会尝试恢复依赖，必要时保留完整头文件。
- `--full` 模式仅做语法检查。宏展开、条件编译和模板可能影响分析结果。提交前请用目标编译选项运行自己的测试，如结果有差异，可用 `--full` 生成完整版本对照。
- 工具使用 Windows 进程和文件接口，已在 Windows、MinGW-w64 GCC 15.1.0 上验证。

## 测试

```powershell
pwsh -NoProfile -File ./verify.ps1
pwsh -NoProfile -File ./verify.ps1 -LibraryRoot ../AlgorithmLibrary/code
```

第一条命令独立构建并测试工具。第二条还会使用指定的 AlgorithmLibrary 头文件进行联测。测试脚本会编译并运行生成的样例。临时文件和可执行文件位于已忽略的 `build/` 下。

[最终版测试记录](results/verification.txt) · [入口与展开逻辑](src/deploy.cpp) · [裁剪与编译检查](src/prune.h)
