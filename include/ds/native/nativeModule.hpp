#pragma once
#include <ds/interpreter.hpp>
#include <ds/parser/function.hpp>
#include <ds/parser/module.hpp>
#include <ds/parser/types/classType.hpp>
#include "externalFunction.hpp"
#include "genericClassType.hpp"

#define DS_OFFSETOF(T, m) (::ds::Size)(::std::size_t) & (reinterpret_cast<char const volatile&>(((T*)nullptr)->m))

namespace ds
{
	struct LanguageContext;

	struct NativeFunction : public Function
	{
		NativeFunction(std::vector<FunctionArgument> arguments, Type* returnType,
			std::string name, ExternalFunctionPointer function)
		{
			this->arguments = arguments;
			this->name = name;
			this->function = function;
			this->returnType = returnType;
		}
		NativeFunction(std::vector<FunctionArgument> arguments, Type* returnType,
			const char* name, ExternalFunctionPointer function)
		{
			this->arguments = arguments;
			this->name = name;
			this->function = function;
			this->returnType = returnType;
		}

		NativeFunction(const NativeFunction&) = default;

		std::vector<FunctionArgument> arguments;
		std::string name;
		ExternalFunctionPointer function = nullptr;
		Type* returnType = nullptr;
		std::string moduleName;
		std::string className;
		ClassType* virtualType = nullptr;
		BytecodeOffset virtualId = 0;
		bool isDiscardable = false;

		ExpressionResult compileCall(bool direct = false) override;
		std::vector<FunctionArgument> getArguments() override;
		Type* getReturnType() override;
		std::string getShortName() const override;
		std::string getFullName() const override;
		bool discardable() const override;

		virtual NativeFunction* create() const
		{
			return new NativeFunction(*this);
		}

		bool isVirtual() const override
		{
			return virtualId != 0;
		}

		virtual BytecodeOffset getVirtualOffset() const
		{
			return virtualId;
		}

		BytecodeBuffer compileCallable(ErrorContext* errors, ParsedScope* with, Type* hintType) const override;
	};

	struct NativeModule
	{
		std::string name;

		NativeFunction* addFunction(const NativeFunction& function);

		template <typename T>
		static RuntimeClass* makePointerClass(T* value, TypeId Id = 0, RuntimeFunction* vTable = nullptr)
		{
			ClassRef<T*> newObject = RuntimeClass::allocateClass(sizeof(T*), Id, vTable);
			newObject.getValue() = value;
			return newObject.classPtr;
		}

		template <typename T>
		static RuntimeClass* makeClass(const T& value, TypeId Id = 0, RuntimeFunction* vTable = nullptr)
		{
			ClassRef<T> newObject = RuntimeClass::allocateClass(sizeof(T), Id, vTable);
			newObject.getValue() = value;
			return newObject.classPtr;
		}

		Type* getType(const std::string& name);

		static void implementInterface(RuntimeClass* toClass, TypeId Id, RuntimeFunction* vTable, Size offset);

		template <typename TNative>
		ClassType* createClass(std::string name, ClassType* derived = nullptr)
		{
			auto cls = new ClassType();
			cls->name = name;
			cls->classSize = sizeof(TNative);
			cls->vTableOffset = UINT32_MAX;
			cls->module = this->name;

			if (derived)
			{
				if (derived->isInterface)
				{
					cls->interfaces.insert({ derived, ClassInterfaceImplementation(0, derived) });
				}
				else
				{
					cls->parent = derived;
				}

				for (auto& i : derived->members)
				{
					ClassMember newMember = i;
					newMember.source = derived;
					cls->members.push_back(i);
				}

				cls->destructor = derived->destructor;

				for (auto& i : derived->methods)
				{
					ClassMethod newMethod = i.second;
					if (derived->isInterface)
					{
						newMethod.interfaceSource = derived;
					}
					cls->methods.insert({ i.first, newMethod });
				}
			}

			this->types.push_back(cls);
			return cls;
		}

		ClassType* createInterface(std::string name)
		{
			auto cls = new ClassType();
			cls->name = name;
			cls->vTableOffset = UINT32_MAX;
			cls->module = this->name;
			cls->isInterface = true;

			this->types.push_back(cls);
			return cls;
		}

		template <typename TNative>
		NativeGenericClassType* createGenericClass(std::string name, std::vector<GenericArgument> args, ClassType* derived = nullptr)
		{
			auto cls = new NativeGenericClassType(args);
			cls->name = name;
			cls->classSize = sizeof(TNative);
			cls->vTableOffset = UINT32_MAX;
			cls->module = this->name;

			if (derived)
			{
				if (derived->isInterface)
				{
					cls->interfaces.insert({ derived, ClassInterfaceImplementation(0, derived) });
				}
				else
				{
					cls->parent = derived;
				}

				for (auto& i : derived->members)
				{
					ClassMember newMember = i;
					newMember.source = derived;
					cls->members.push_back(i);
				}

				for (auto& i : derived->methods)
				{
					ClassMethod newMethod = i.second;
					if (derived->isInterface)
					{
						newMethod.interfaceSource = derived;
					}
					cls->methods.insert({ i.first, newMethod });
				}
			}

			this->types.push_back(cls);
			return cls;
		}

		template <typename T>
		void addConstant(std::string name, Type* type, T value)
		{
			BinaryBuffer buf;

			buf.addValue<T>(value);

			this->constants.insert({ name, { type, buf } });
		}

		EnumType* createEnum(std::string name);

		void addEnumIntValue(EnumType* type, std::string name, int value);

		template <typename T>
		void addEnumValue(EnumType* type, std::string name, T value)
		{
			addEnumIntValue(type, name, int(value));
		}

		ds::TypeId addAttribute(Attribute* attrib);

		void addClassConstructor(ClassType* type, const NativeFunction& function);
		void setClassDestructor(ClassType* type, const NativeFunction& function);
		void addClassMethod(ClassType* type, const NativeFunction& function);
		void addClassVirtualMethod(ClassType* type, const NativeFunction& function, BytecodeOffset virtualId);

		void addType(Type* newType)
		{
			newType->module = this->name;
			this->types.push_back(newType);
		}

		void initialize();

		Module create() const;

		const std::vector<NativeFunction*>& getFunctions() const
		{
			return this->functions;
		}

	private:
		std::vector<NativeFunction*> functions;
		std::vector<Attribute*> attributes;
		std::vector<Type*> types;
		std::vector<EnumType*> enums;
		std::map<std::string, std::pair<Type*, BinaryBuffer>> constants;
	};
} // namespace ds