#pragma once
#include <ds/parser/tokens.hpp>
#include <ds/parser/symbolDefinition.hpp>
#include <optional>
#include <ds/languageTypes.hpp>

namespace ds
{
	class Function;
	struct ScopeVariable;
	struct ParsedClassMember;
	struct ClassMember;
	class ClassType;
	struct GenericParseData;
	class Attribute;
	class Type;

	struct ScannedFunctionUsage
	{
		enum class Kind
		{
			functionCall,
			functionDefinition,
			functionReference,
			classMember,
			constructor,
		};

		Token at;
		TokenPos argEnd;
		Kind kind = Kind::functionCall;
		std::string name;
		std::string shortName;
		std::optional<SymbolDefinition> definition;
		std::string returnType;

		TypeId returnTypeId = 0;
		std::vector<std::pair<std::string, std::string>> arguments;

		bool isVirtual = false;

		ScannedFunctionUsage(Function* from, Token atToken, Kind kind, TokenPos argEnd = TokenPos(),
			std::string docComment = "");
		ScannedFunctionUsage(Function* from, const GenericParseData* generic, Token atToken, Kind kind,
			TokenPos argEnd = TokenPos());
	};

	struct ScannedFunction
	{
		ScannedFunction(Function* from, std::string docString);
		ScannedFunction() = default;

		SymbolDefinition at;
		std::string shortName;
		std::string docComment;
		std::string returnType;
		std::vector<std::pair<std::string, std::string>> arguments;

		TypeId returnTypeId = 0;
		bool isVirtual = false;
	};

	struct ScannedVariable
	{
		Token at;
		std::string name;
		std::string defaultValue;
		std::optional<SymbolDefinition> definition;
		std::string type;
		std::string inClass;
		TypeId typeId = 0;
		bool isThis = false;

		enum class Kind
		{
			localVariable,
			classMember,
			constant,
		};

		Kind kind = Kind::localVariable;

		ScannedVariable(ScopeVariable* from, Token atToken);

		ScannedVariable(ParsedClassMember* from, ClassType* inClass, ParsedFile* file, Token atToken);

		ScannedVariable(ClassMember* from, ClassType* inClass, ParsedFile* file, Token atToken);
		ScannedVariable()
		{

		}
	};

	struct ScannedTypeUsage
	{
		Token at;
		std::string fullName;
		std::string module;
		TypeId id = 0;
		bool isClass = false;
		bool isPrimitive = true;
		bool isAttribute = false;
		bool isInterface = false;

		ScannedTypeUsage(Token at, Type* type);
		ScannedTypeUsage(Token at, Attribute* attrib);

		explicit ScannedTypeUsage(Token at)
		{
			this->at = at;
			this->fullName = at.string;
		}

		ScannedTypeUsage()
		{

		}
	};

	class ScannedMember
	{
	public:
		TypeId memberTypeId;
		std::string memberTypeName;
		std::string name;
	};

	class ScannedType
	{
	public:
		std::string name;
		TypeId id = 0;

		std::optional<SymbolDefinition> definition;

		std::vector<ScannedMember> members;
		std::vector<ScannedFunctionUsage> methods;
	};

	class ScannedEnum
	{
	public:
		std::string name;
		TypeId id = 0;
		std::vector<std::string> values;
	};

	struct ScannedScopeVariable
	{
		std::string name;
		TypeId type = 0;
		bool isThis = false;
	};

	class ScannedScope
	{
	public:

		TokenPos start;
		TokenPos end;

		std::vector<ScannedScopeVariable> localVariables;
	};
}