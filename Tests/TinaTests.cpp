#include "Tina/TinaBytecode.h"
#include "Tina/TinaRunTime.h"

#include <algorithm>
#include <iostream>
#include <sstream>

namespace
{
using namespace tzw;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void testBytecode(TinaCompiler& compiler, TinaRunTime& runtime)
{
    const TinaProgram original = compiler.compile(R"Tina(
var bias = -7
function add(n) { return n + bias }
function apply(f, n) { return f(n) }
function main() { return [apply(add, amount), "add", 1.25, true, false] }
)Tina");
    std::ostringstream output;
    serializeTinaProgram(original, output);
    std::string bytes = output.str();
    require(isTinaBytecode(bytes) && !isTinaBytecode("var x = 1"), "bytecode header detection");
    const size_t addName = bytes.find("add");
    require(addName != std::string::npos && bytes.find("add", addName + 3) == std::string::npos,
            "identifier and string literal share one bytecode string");

    const TinaProgram restored = unserializeTinaProgram(bytes);
    std::ostringstream rewritten;
    serializeTinaProgram(restored, rewritten);
    require(rewritten.str() == bytes, "deserialized TinaProgram preserves every encoded field");
    const TinaBindings inputs{{"amount", TinaVal{20}}};
    require(runtime.execute(&restored, "main", inputs).toStr() == "[13, add, 1.25, true, false]",
            "restored program executes named entry with host globals and nested indirect calls");
    require(runtime.execute(&restored).m_type == TinaValType::NIL,
            "restored top-level statements take precedence over implicit main");

    for (size_t size = 0; size < bytes.size(); ++size)
    {
        try
        {
            unserializeTinaProgram(bytes.substr(0, size));
            throw std::runtime_error("truncated bytecode loaded successfully");
        }
        catch (const TinaError&)
        {
        }
    }
}

void testAddressLifetime(TinaCompiler& compiler, TinaRunTime& runtime)
{
    const TinaProgram sample = compiler.compile("var a = 5; var b = &a; (*b) = 100; [a, *b, b == &a]");
    require(sample.m_globalNames == std::vector<std::string>{"a", "b"} &&
                runtime.execute(&sample).toStr() == "[100, 100, true]", "numeric global slots and indirect write");

    const TinaProgram pack = compiler.compile("var x = 5, values = [6]; [&x, values, &values[0], &values[0]]");
    TinaVal result = runtime.execute(&pack);
    const TinaVal globalRef = (*result.m_array)[0];
    const TinaVal elementRef = (*result.m_array)[2];
    require(globalRef.m_type == TinaValType::REF && globalRef.addressRegion() == TinaAddressRegion::GLOBAL &&
                globalRef.toStr() == "<expired reference>", "global address expires when execute returns");
    require(elementRef.m_type == TinaValType::REF && elementRef.addressRegion() == TinaAddressRegion::ARRAY_ELEMENT &&
                elementRef == (*result.m_array)[3], "array element has one stable address");
    require(!((*runtime.execute(&pack).m_array)[0] == globalRef), "reused global slot gets a fresh address");

    const TinaProgram update = compiler.compile("*p = 9; [items[0], p == &items[0]]");
    require(TinaRunTime().execute(&update, {}, {{"p", elementRef}, {"items", (*result.m_array)[1]}}).toStr() ==
                "[9, true]", "live element address survives execution and runtime boundaries");
    result = TinaVal{};
    require(elementRef.toStr() == "<expired reference>", "numeric addresses do not keep an array alive");

    const TinaProgram indirect = compiler.compile("var a = 1, b = &a, c = &b; **c = 7; [a, *b, **c]");
    require(runtime.execute(&indirect).toStr() == "[7, 7, 7]", "each indirect operand follows exactly one address");
    const TinaProgram sharedGlobals = compiler.compile("var x = 4, p = &x; function main() { *p += 1; return x }");
    require(runtime.execute(&sharedGlobals, "main") == TinaVal{5}, "top-level and named entry share global addresses");

    const std::string setup = "var a = 0\nfunction setup() { a = [7]; return &a[0] }\nvar p = setup()\n";
    for (const char* discarded : {"", "a\n", "if (a == a) { a }\n",
                                  "var i = 0; while (i < 1 and a == a) { i += 1; continue }\n"})
    {
        const TinaProgram program = compiler.compile(setup + discarded + "a = 0; *p");
        try
        {
            runtime.execute(&program);
            throw std::runtime_error("discarded expression kept the old array alive");
        }
        catch (const TinaError& error)
        {
            require(std::string(error.what()) == "cannot dereference an expired reference", "temporary lifetime");
        }
    }
    const TinaProgram alias = compiler.compile(setup + "var keep = a; a = 0; *p");
    require(runtime.execute(&alias) == TinaVal{7}, "a named owner keeps the array alive");

    std::string output;
    TinaRunTime observing([&](const std::string& line) { output += line; });
    const TinaProgram invalidLeft = compiler.compile("function rhs() { print 12; return 3 }\n*42 = rhs()");
    try
    {
        observing.execute(&invalidLeft);
        throw std::runtime_error("expected invalid assignment target");
    }
    catch (const TinaError& error)
    {
        require(output.empty() && error.m_location.m_line == 2 &&
                    std::string(error.what()) == "dereference requires a reference", "check the target before the RHS");
    }
}

void testDynamicStack(TinaCompiler& compiler, TinaRunTime& runtime)
{
    TinaProgram popped = compiler.compile("3", true);
    popped.m_functions[0].m_registerCount = 2;
    ILCmd address{ILCommandType::ADDRESS_OF, {}, 1, 1};
    address.m_targetKind = ILLocationKind::LOCAL;
    ILCmd read{ILCommandType::LOAD, {}, 0, 1};
    read.m_targetKind = ILLocationKind::INDIRECT;
    popped.m_cmdList = {
        {ILCommandType::MOV, {}, 0, TINA_SP_REGISTER},
        {ILCommandType::ADD_SP, {}, 1}, address,
        {ILCommandType::MOV, {}, TINA_SP_REGISTER, 0},
        {ILCommandType::ADD_SP, {}, 1}, read,
        {ILCommandType::RET, {}, 0}
    };
    try
    {
        runtime.execute(&popped);
        throw std::runtime_error("popped stack address should be expired");
    }
    catch (const TinaError& error)
    {
        require(std::string(error.what()) == "cannot dereference an expired reference",
                "regrowing the same physical stack does not revive a popped address");
    }

    TinaProgram nested = compiler.compile("function outer(x) { return inner(x) }\nfunction inner(x) { return x }\nouter(8)");
    const size_t inner = nested.m_entries.at("inner");
    const size_t outerEntry = nested.m_functions[nested.m_entries.at("outer")].m_entryAddr;
    const auto outerCall = std::find_if(nested.m_cmdList.begin() + outerEntry, nested.m_cmdList.end(),
        [](const ILCmd& cmd) { return cmd.m_type == ILCommandType::CALL; });
    nested.m_cmdList.insert(outerCall, {ILCommandType::ADD_SP, {}, 3});
    ++nested.m_functions[inner].m_entryAddr;
    require(runtime.execute(&nested) == TinaVal{8}, "RET drops outstanding temporary slots in one unwind");

    const TinaProgram recursion = compiler.compile(R"Tina(
function walk(n, previous)
{
    if (n == 0) { *previous = 20; return &n != previous }
    var different = walk(n - 1, &n)
    return different and n == 20
}
walk(1, 0)
)Tina");
    require(runtime.execute(&recursion) == TinaVal{true}, "recursive activations have distinct live parameter addresses");
}
}

int main()
{
    try
    {
        TinaCompiler compiler;
        TinaRunTime runtime;
        testBytecode(compiler, runtime);
        testAddressLifetime(compiler, runtime);
        testDynamicStack(compiler, runtime);
        const auto execute = [&](const TinaProgram& program) { return runtime.execute(&program); };
        const auto evaluate = [&](const std::string& source)
        {
            return execute(compiler.compile(source, true));
        };
        require(evaluate("5 / 2") == TinaVal{int64_t{2}}, "integer division");
        require(evaluate("-5 / 2") == TinaVal{int64_t{-2}}, "negative integer division");
        require(evaluate("5 / 2.0") == TinaVal{2.5}, "mixed division");
        require(evaluate("5 / 2 + 0.0") == TinaVal{2.0}, "per-operation promotion");
        require(evaluate("20 * 1.25") == TinaVal{25.0}, "mixed multiplication");
        require(evaluate("16777217") == TinaVal{int64_t{16777217}}, "integer literal precision");
        require(evaluate("-9223372036854775808") == TinaVal{int64_t{-9223372036854775807 - 1}}, "minimum integer");
        require(evaluate("false and (1 / 0 == 0)") == TinaVal{false}, "and short-circuit");
        require(evaluate("true or false and (1 / 0 == 0)") == TinaVal{true}, "or short-circuit and precedence");
        require(evaluate("false or true and 1 == 1.0") == TinaVal{true}, "mixed equality and logical precedence");

        const TinaProgram formula = compiler.compile("Dmg = 20\r\nDmg *\r\n (attackPower // multiplier\r\n )", false);
        require(runtime.execute(&formula, {}, {{"attackPower", 1.25}}) == TinaVal{25.0}, "formula input");
        require(runtime.execute(&formula, {}, {{"attackPower", 1.5}}) == TinaVal{30.0}, "repeated formula evaluation");
        require(execute(compiler.compile("a = 4; a += 4\na -= 2\na *= 2\na /= 5")) ==
                    TinaVal{int64_t{2}}, "compound assignments and statement separators");

        const TinaProgram declarations = compiler.compile(R"Tina(
value = 10
var bonus = 2
function adjust(delta)
{
    var value = delta
    bonus = bonus + value
    return value + bonus
}
[adjust(3), value, bonus]
)Tina");
        require(runtime.execute(&declarations).toStr() == "[8, 10, 5]",
                "top-level declarations, global writes, and local shadowing");

        for (const char* source : {"function assign() { missing = 1 }\nassign()",
                            "var missing\nfunction read() { return missing }\nread()",
                            "if (false) { missing = 1 }\nfunction add() { missing += 1 }\nadd()"})
        {
            try
            {
                execute(compiler.compile(source));
                throw std::runtime_error("using an unset global from a function should fail");
            }
            catch (const TinaError& error)
            {
                require(std::string(error.what()) == "global 'missing' has no value",
                        "diagnostic for an unset global");
            }
        }

        const TinaProgram indexedWrite = compiler.compile(R"Tina(
array = [[10, 20], [30]]
original = array
calls = 0
function base()
{
    calls += 1
    return array
}
function index()
{
    calls += 10
    return 1
}
function rhs(amount)
{
    array[0][1] = 99
    array = [[100, 200]]
    return amount
}
base()[0][index()] += rhs(5)
[original[0][1], array[0][1], calls]
)Tina");
        require(runtime.execute(&indexedWrite).toStr() == "[25, 200, 11]",
                "evaluate the array and index once, capture the old value before the RHS");

        const TinaProgram references = compiler.compile(R"Tina(
var a = 5, b = &a, copy = b, c = 10
*b = 6
b = &c
*b += 2
[*copy, b == &c, copy != b, c, 2 * *copy, &*copy == &a]
)Tina");
        require(execute(references).toStr() == "[6, true, true, 12, 12, true]",
                "references copy, rebind, compare by target, and use normal unary precedence");

        const TinaProgram referenceArgument = compiler.compile(R"Tina(
function update(p)
{
    var extra = 3
    *p = [extra]
}
function caller(n)
{
    var p = &n
    update(p)
    return n
}
caller(7)
)Tina");
        require(execute(referenceArgument).toStr() == "[3]", "reference to a live parameter survives a nested call");

        const TinaProgram referenceTarget = compiler.compile(R"Tina(
var array = [10, 20], original = array, calls = 0
function index()
{
    calls += 1
    return 0
}
var p = &array[index()]
function rhs()
{
    array = [30, 40]
    p = &array[1]
    return 3
}
*p += rhs()
[original[0], array[1], *p, calls]
)Tina");
        require(execute(referenceTarget).toStr() == "[13, 40, 40, 1]",
                "element address and compound assignment target each resolve once");

        const TinaProgram referenceCode = compiler.compile(R"Tina(
var global = 1
var globalRef = &global
function modify()
{
    var local = [2]
    var localRef = &local
    var elementRef = &local[0]
    *elementRef = 3
    var otherRef = &*elementRef
    return *otherRef
}
modify()
)Tina");
        std::vector<ILLocationKind> addressKinds;
        std::vector<ILCommandType> indirectAccess;
        std::vector<size_t> indirectOperands;
        for (const ILCmd& command : referenceCode.m_cmdList)
        {
            if (command.m_type == ILCommandType::ADDRESS_OF)
            {
                addressKinds.push_back(command.m_targetKind);
                if (command.m_targetKind == ILLocationKind::LOCAL)
                    require(command.m_B == 4, "local offsets account for locals declared after the access");
            }
            if (command.m_targetKind == ILLocationKind::INDIRECT)
            {
                indirectAccess.push_back(command.m_type);
                indirectOperands.push_back(command.m_B);
            }
        }
        require(addressKinds == std::vector<ILLocationKind>{ILLocationKind::GLOBAL, ILLocationKind::LOCAL,
                                                           ILLocationKind::ELEMENT},
                "direct locations produce an address value");
        require(indirectAccess == std::vector<ILCommandType>{ILCommandType::CHECK_LOCATION, ILCommandType::STORE,
                                                            ILCommandType::CHECK_LOCATION, ILCommandType::LOAD},
                "writes check before the RHS, &* checks its address, and reads resolve once");
        require(indirectOperands[0] == indirectOperands[1], "write through the originally checked address");

        for (const auto& test : {
                 std::pair{"&(1 + 2)", "expected a variable, array element or dereference after '&'"},
                 std::pair{"*42", "dereference requires a reference"},
                 std::pair{"&missing", "global 'missing' has no value"},
                 std::pair{"&[1][2]", "array index 2 is out of bounds"},
                 std::pair{"function address() { var n = 5; return &n }\n"
                           "function reuse() { var n = 7; return n }\n"
                           "var p = address(); reuse(); *p", "cannot dereference an expired reference"},
                 std::pair{"function address() { var a = [5]; return &a[0] }\n"
                           "var p = address(); *p = 7", "cannot dereference an expired reference"},
                 std::pair{"var array = 0\n"
                           "function address() { array = [5]; return &array[0] }\n"
                           "function destroy() { array = 0; return 7 }\n"
                           "var p = address(); *p = destroy()", "cannot dereference an expired reference"}})
        {
            try
            {
                execute(compiler.compile(test.first));
                throw std::runtime_error("invalid reference operation should fail");
            }
            catch (const TinaError& error)
            {
                require(std::string(error.what()) == test.second, "reference diagnostic");
            }
        }

        const TinaProgram functionCase = compiler.compile(R"Tina(
function sum(count)
{
    if (count <= 0)
        return 0
    else
        return count + sum(count - 1)
}
function main()
{
    var i
    i = 0
    while (true)
    {
        i += 1
        if (i == 2) { continue; }
        if (i >= 3) { break }
    }
    print sum(i)
    return i
}
)Tina");
        std::string output;
        TinaRunTime printing([&](const std::string& line) { output = line; });
        require(printing.execute(&functionCase) == TinaVal{int64_t{3}} && output == "6", "function calls and output sink");

        const TinaProgram stackCase = compiler.compile(R"Tina(
function callee(arg)
{
    var local = arg
    print local
    return local
}
function caller(arg)
{
    var saved = arg
    callee(saved)
    print saved
    return saved
}
caller(7)
)Tina");
        TinaExecutionState state;
        std::vector<size_t> observedStackPointers;
        TinaRunTime observing([&](const std::string&) { observedStackPointers.push_back(state.getStackPointer()); });
        require(observing.execute(&stackCase, {}, {}, &state) == TinaVal{int64_t{7}} &&
                    observedStackPointers == std::vector<size_t>{6, 3} && state.getStackPointer() == 0,
                "SP includes one return PC per nested call and returns to zero");

        TinaProgram stackRegister = compiler.compile("3", true);
        stackRegister.m_cmdList = {
            {ILCommandType::MOV, {}, 0, TINA_SP_REGISTER},
            {ILCommandType::ADD_SP, {}, 3},
            {ILCommandType::MOV, {}, TINA_SP_REGISTER, 0},
            {ILCommandType::RET, {}, 0}
        };
        const TinaVal savedSP = execute(stackRegister);
        require(savedSP.m_type == TinaValType::REF && savedSP.addressRegion() == TinaAddressRegion::STACK &&
                    savedSP.toStr() == "<expired reference>", "SP is a stack-region reference scoped to its execution");

        TinaProgram stackRelative = compiler.compile("3", true);
        ILCmd storeAtTop{ILCommandType::STORE, {}, 0, 1};
        storeAtTop.m_targetKind = ILLocationKind::LOCAL;
        ILCmd loadBelowTop{ILCommandType::LOAD, {}, 0, 2};
        loadBelowTop.m_targetKind = ILLocationKind::LOCAL;
        stackRelative.m_cmdList = {
            {ILCommandType::ADD_SP, {}, 2},
            {ILCommandType::LOAD_CONST, {}, 0, 0},
            storeAtTop,
            {ILCommandType::ADD_SP, {}, 1},
            loadBelowTop,
            {ILCommandType::RET, {}, 0}
        };
        require(execute(stackRelative) == TinaVal{int64_t{3}}, "local operands use the current SP");

        try
        {
            execute(compiler.compile("function divide(x) { return x / 0 }\n"
                                     "function outer() { return divide(3) }\nouter()"));
            throw std::runtime_error("division by zero in a nested call should fail");
        }
        catch (const TinaError& error)
        {
            require(error.m_location.m_line == 1 && error.m_callStack.size() == 2 &&
                    error.m_callStack[0].first == "outer" && error.m_callStack[0].second.m_line == 2 &&
                    error.m_callStack[1].first == "<top level>" && error.m_callStack[1].second.m_line == 3,
                    "explicit call frames retain the Tina traceback");
        }

        std::string largeProgram = "x = 0\nif (false) {\n";
        for (int i = 0; i < 300; ++i)
            largeProgram += "x += 1\n";
        largeProgram += "}\nx\n";
        require(execute(compiler.compile(largeProgram)) == TinaVal{int64_t{0}}, "wide instruction addresses");

        try
        {
            evaluate("[1][-1]");
            throw std::runtime_error("out-of-bounds index should fail");
        }
        catch (const TinaError& error)
        {
            require(error.m_location.m_column == 4, "array index error location");
        }
        try
        {
            execute(compiler.compile("a = 1\r\nb = )"));
            throw std::runtime_error("invalid expression should fail");
        }
        catch (const TinaError& error)
        {
            require(error.m_location.m_line == 2 && error.m_location.m_column == 5, "syntax error location");
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
