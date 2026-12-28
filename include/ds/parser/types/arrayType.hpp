#pragma once
#include "classType.hpp"
#include <map>

namespace ds
{
	struct ParseContext;

	class ArrayType : public ClassType
	{
	public:
		ArrayType(Type* baseType, TypeRegistry* registry);
		~ArrayType();

		ExpressionResult compileOperator(Operator operatorType, ExpressionResult& first,
			ExpressionResult& second, ParsedScope* with) override;
		ExpressionResult compileValue(Token first, TokenLine& line, ErrorContext* errors,
			ParsedScope* with, Type* hintType) override;
		ExpressionResult compileCast(ExpressionResult value, ParsedScope* with) override;
		ExpressionResult compileIndex(ExpressionResult thisValue, ExpressionResult indexValue,
			ErrorContext* errors, bool setMember, ParsedScope* with) override;

		ExpressionResult getLength(BytecodeBuffer thisValue, ParseContext* context);

		ExpressionResult makeArrayValue(std::vector<ExpressionResult> values, ParsedScope* with);
		void applyName() override;

		std::vector<Type*> getGenericTypes() override
		{
			return { baseType };
		}

		Type* instantiateGeneric(std::vector<Type*> types, Token at,
			ErrorContext* with, TypeRegistry* registry) override
		{
			return registry->getArray(types[0]);
		}

		Type* instantiateGeneric(std::vector<Type*> types, Token at,
			ErrorContext* with, TypeRegistry* registry) override
		{
			if (types[0] != nullptr)
			{
				return registry->getArray(types[0]);
			}
			return nullptr;
		}

		static constexpr inline TypeId ARRAY_BASE_TYPE = typeIdFromName("<array>");

		Type* baseType;
	};
} // namespace ds
