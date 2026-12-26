#include <ds/parser/parseClass.hpp>
#include <ds/parser/parser.hpp>
#include <ds/parser/parseScope.hpp>
#include <ds/service/languageService.hpp>
#include <ds/parser/parseExpression.hpp>
#include <algorithm>

using namespace ds;

bool ds::ParsedClass::scanLine(std::vector<AttribInfo>& currentAttributes, ErrorContext* errors, ParsedFile* file)
{
	TokenLine currentLine = classStream.next(errors);

	if (currentLine.empty())
		return false;

	auto type = file->getType(currentLine, errors);

	// Class member variable
	if (type)
	{
		Token name = currentLine.get();
		name.checkIsName(errors);

		std::vector<Token> value;

		if (!currentLine.empty())
		{
			if (!currentLine.expect("=", errors))
			{
				value = currentLine.getUntil("", errors);

				if (value.empty())
				{
					errors->error(ErrorCode::parseUnexpectedEof, currentLine.previous(), "Expected a value after '='");
				}
			}
		}
		addMember(name, type, value, false).attributes = currentAttributes;
		currentAttributes.clear();

		return true;
	}

	currentLine.position = 0;

	bool isVirtual = false;
	bool isOverride = false;
	bool isAsync = false;
	std::vector<Token> modifiers;

	Token next = currentLine.get();

	if (next == "[")
	{
		auto attribTokens = currentLine.getUntil("]", errors);

		if (attribTokens.empty())
		{
			errors->error(ErrorCode::parseUnexpectedToken, next, "Expected an attribute name after '['");
			return true;
		}

		currentAttributes.push_back(AttribInfo(attribTokens));
		return true;
	}

	while (true)
	{
		if (next == "virtual" || next == "override")
		{
			isVirtual = true;
			if (next == "override")
			{
				isOverride = true;
			}
			modifiers.push_back(next);
			next = currentLine.get();
			continue;
		}
		if (next == "async")
		{
			isAsync = true;
			next = currentLine.get();
			continue;
		}

		break;
	}

	if (next == "fn")
	{
		auto* fn = new ParsedFunction();
		fn->functionModule = file->fileModule;
		fn->functionIsVirtual = isVirtual;
		fn->isOverride = isOverride;
		fn->isAsync = isAsync;
		fn->scanDeclaration(currentLine, classStream, file, errors);
		fn->inClass = this;

		if (fn->name == "new")
		{
			fn->returnType = thisType;
			if (isOverride || isVirtual)
			{
				errors->error(ErrorCode::parseInvalidFunctionSpecifier, fn->name,
					"Class constructor cannot be virtual");
			}
			if (isAsync)
			{
				errors->error(ErrorCode::parseInvalidFunctionSpecifier, fn->name,
					"Class constructor cannot be async");
			}
		}
		else if (fn->name == "delete")
		{
			if (fn->returnTypeTokens.size())
			{
				errors->error(ErrorCode::parseInvalidType, fn->returnTypeTokens[0],
					"The delete function cannot have a return value.");
			}
			if (isOverride || isVirtual)
			{
				errors->error(ErrorCode::parseInvalidFunctionSpecifier, fn->name,
					"Class destructor cannot be virtual");
			}
			if (isAsync)
			{
				errors->error(ErrorCode::parseInvalidFunctionSpecifier, fn->name,
					"Class destructor cannot be async");
			}
			this->usedDestructor = fn;
		}


		fn->attributes = currentAttributes;
		currentAttributes.clear();
		this->methods.push_back(fn);
		return true;
	}

	if (isFileClass)
	{
		if (next == "using")
		{
			auto& usingName = currentLine.get();

			file->usings[usingName.string] = nullptr;
			file->updateUsings();
			return true;
		}
	}

	errors->error(ErrorCode::parseUnexpectedToken,
		next, "Unexpected '" + next.string + "' in class definition");

	return true;
}

void ds::ParsedClass::scanDerived(BytecodeOffset& position, std::vector<ClassMember>& members,
	std::map<std::string, ClassMethod>& methods, ParseContext* context, ParsedFile* file)
{
	if (this->isInterface && !this->derivedFrom.empty())
	{
		context->errors.error(ErrorCode::parseInvalidType, this->name, "Interface cannot inherit from other types.");
		return;
	}

	for (auto& i : this->derivedFrom)
	{
		TokenLine line;
		line.lineTokens = &i;

		bool isInterface = false;

		if (line.peek() == "is")
		{
			isInterface = true;
			line.get();
		}

		Type* type = file->getType(line, &context->errors);

		if (!type)
		{
			context->errors.error(ErrorCode::parseExpectedName, line.peek(),
				"Expected a type name, got " + line.peek().string);
			continue;
		}

		ClassType* classType = type->asClass();

		if (!classType)
		{
			context->errors.error(ErrorCode::parseInvalidType, line.previous(),
				"Cannot inherit from '" + Type::toString(type) + "', it isn't a class.");
			continue;
		}

		if (classType->languageClass)
		{
			classType->languageClass->scanClass(context, classType->languageClass->definitionFile);
			for (auto& m : classType->languageClass->members)
			{
				auto [value, success] = this->members.insert(m);
				value->second.isDerived = true;
			}
		}

		for (auto& j : classType->interfaces)
		{
			this->thisType->interfaces.insert(j);
		}

		if (isInterface && !classType->isInterface)
		{
			context->errors.error(ErrorCode::parseInvalidType, *i.begin(),
				"Expected an interface, got " + Type::toString(classType));
		}
		else if (!isInterface && classType->isInterface)
		{
			context->errors.error(ErrorCode::parseInvalidType, *i.begin(),
				"A non interface class, got " + Type::toString(classType));
		}


		if (classType->isInterface)
		{
			thisType->interfaces.insert({ classType, ClassInterfaceImplementation(position, thisType) });
			position += Size(sizeof(RuntimeClass));
		}
		else
		{
			if (thisType->parent)
			{
				context->errors.error(ErrorCode::parseInvalidType, *i.begin(),
					"Can only derive from a single class. First class is " + Type::toString(thisType->parent));
			}
			thisType->parent = classType;
		}

		for (ClassMember j : classType->members)
		{
			j.offset += position;
			j.source = classType;
			members.push_back(j);
		}

		for (auto& j : classType->methods)
		{
			ClassMethod m = j.second;
			if (classType->isInterface)
				m.interfaceSource = classType;
			methods.insert({ j.first, m });
		}
		position += Size(classType->classSize);
	}
}

ParsedClassMember& ds::ParsedClass::addMember(Token name, ds::Type* type,
	const std::vector<ds::Token>& valueTokens, bool builtIn)
{
	if (builtIn)
	{
		auto [newMember, added] = this->builtInMembers.insert({ name,
			ParsedClassMember{
				.type = type,
				.name = name,
				.value = valueTokens,
			} });

		return newMember->second;
	}
	auto [newMember, added] = this->members.insert({ name,
		ParsedClassMember{
			.type = type,
			.name = name,
			.value = valueTokens,
		} });

	return newMember->second;
}

Function* ds::ParsedClass::getDefaultConstructor()
{
	if (this->thisType->constructors.empty())
	{
		return &this->constructor;
	}

	for (auto& i : this->thisType->constructors)
	{
		if (i->getArguments().empty())
		{
			return i;
		}
	}
	return &this->constructor;
}

void ds::ParsedClass::compileDestructor(ParseContext* context, ErrorContext* errors, ParsedFile* file)
{
	BytecodeBuffer destructorCode;
	ParsedScope destructorScope;
	destructorScope.scopeFile = file;
	destructorScope.context = context;
	destructorScope.code = &destructorCode;
	destructorScope.setClass(this, false);

	auto cleanupCode = BytecodeBuffer();

	for (auto& i : this->members)
	{
		auto unrefCode = i.second.type->compileUnref();

		if (unrefCode.instructions.size())
		{
			cleanupCode.addBuffer(destructorScope.thisVariable->readValue(&destructorScope));
			cleanupCode.addBuffer(i.second.readValue());
			cleanupCode.addBuffer(unrefCode);
		}
	}

	if (cleanupCode.instructions.size())
	{
		auto& destructorBytecode = context->compiler.functions[baseDestructor.getFullName()];
		baseDestructor.code = &destructorBytecode;

		baseDestructor.code->addBuffer(destructorCode);
		baseDestructor.code->addBuffer(cleanupCode);

		baseDestructor.code->addBuffer(destructorScope.compileScopeExit(0, false));
		baseDestructor.code->addOperation(BytecodeOp::ret);
	}
	else
	{
		baseDestructor.code = nullptr;
		if (&baseDestructor == this->usedDestructor)
		{
			this->usedDestructor = nullptr;
			thisType->destructor = this->usedDestructor;
		}
	}
}

void ds::ParsedClass::compileBaseConstructor(ParseContext* context, ErrorContext* errors, ParsedFile* file)
{
	if (thisType->parent && thisType->parent->languageClass)
	{
		thisType->parent->languageClass->fullCompile(context, thisType->parent->languageClass->definitionFile);
	}

	auto& constructorBytecode = context->compiler.functions[constructor.getFullName()];
	this->constructor.code = &constructorBytecode;

	ParsedScope constructorScope;
	constructorScope.scopeFile = file;
	constructorScope.context = context;
	constructorScope.code = this->constructor.code;
	auto& code = constructorScope.code;

	if (thisType->parent)
	{
		bool foundConstructor = false;
		for (auto& c : thisType->parent->constructors)
		{
			if (c->getArguments().empty())
			{
				code->addBuffer(c->compileCall().code);
				foundConstructor = true;
				break;
			}
		}

		// The constructor already calls the class's base constructor, so only call it when there is no valid
		// constructor function to call.
		if (!foundConstructor && thisType->parent->baseConstructor)
		{
			code->addBuffer(thisType->parent->baseConstructor->compileCall().code);
		}
	}
	constructorScope.setClass(this, true);

	for (auto& [interface, impl] : thisType->interfaces)
	{
		if (interface->languageClass)
		{
			interface->languageClass->fullCompile(context, file);
		}

		code->addBuffer(constructorScope.thisVariable->readValue(&constructorScope));
		BinaryBuffer args;
		args.addValue(impl.offset);
		args.addValue(createInterfaceVTable(interface, impl.originClass, context, errors, file));
		code->addOperation(BytecodeOp::implInterface, args);
		bool foundConstructor = false;
		for (auto& [p, _] : this->thisType->interfaces)
		{
			for (auto& c : p->constructors)
			{
				if (c->getArguments().empty())
				{
					code->addBuffer(c->compileCall().code);
					foundConstructor = true;
					break;
				}
			}
		}
		if (!foundConstructor && interface->baseConstructor)
		{
			code->addBuffer(interface->baseConstructor->compileCall().code);
		}
		args.clear();
		args.addValue<Size>(sizeof(RuntimeClass*));
		code->addOperation(BytecodeOp::pop, args);
	}

	compileMembers(code, &constructorScope, errors);

	// Return a reference to this.
	code->addBuffer(constructorScope.thisVariable->readValue(&constructorScope));
	code->addBuffer(constructorScope.compileScopeExit(0, false));
	code->addOperation(BytecodeOp::ret);

	compileConstructor(context, errors, file);
}

#if WITH_LANGUAGE_SERVICE
void ds::ParsedClass::serviceCompile(ParseContext* context, ErrorContext* errors, ParsedFile* file)
{
	ParsedScope scope;
	BytecodeBuffer code;
	scope.scopeFile = this->definitionFile;
	scope.context = context;
	scope.code = &code;

	scope.setClass(this, false);
	compileMembers(&code, &scope, &context->errors);

	// Make it so that the service always sees this inside the class.
	auto s = ScannedScope(name.position, classStream.last);

	s.localVariables.push_back(ScannedScopeVariable{
		.name = "this",
		.type = thisType->id,
		.isThis = true });

	context->service->files[file->name].scopes.push_back(s);

	if (thisType->parent)
	{
		BytecodeOffset offset = 0;
		handleParentClass(offset, thisType->parent, context, errors, file);
	}

	for (auto& [interface, impl] : thisType->interfaces)
	{
		createInterfaceVTable(interface, impl.originClass, context, errors, file);
	}

	for (auto& i : this->methods)
	{
		if (!i->foundOverride && i->isOverride)
		{
			errors->error(ErrorCode::parseInvalidOverride, i->name,
				"Could not find any function that " + i->name.string + " can override.");
		}
	}
}
#endif

void ds::ParsedClass::compileMembers(BytecodeBuffer* code, ParsedScope* scope, ErrorContext* errors)
{
	for (auto& [name, member] : this->members)
	{
		if (member.isDerived)
		{
			continue;
		}
		if (member.value.empty())
		{
			if (!member.type->hasDefaultValue)
			{
				errors->error(ErrorCode::parseInvalidType, member.name,
					"The type '" + Type::toString(member.type) + "' requires an initial value.");
			}
			continue;
		}

		TokenLine valueLine;
		valueLine.lineTokens = &member.value;
		auto varExpr = Expression::pushExpression(valueLine, errors, false, member.type, scope);
		valueLine.expectEndOfLine(errors);
		varExpr.compileToType(member.name, member.type, scope, errors);
		if (varExpr.valid)
		{
			code->addBuffer(varExpr.code);
			code->addBuffer(varExpr.type->compileMove(scope));
			code->addBuffer(scope->thisVariable->readValue(scope));

			code->pushInt(member.offset);
			code->pushInt(member.type->size);

			code->addOperation(BytecodeOp::setClassMember);
			valueLine.expectEndOfLine(errors);
		}
	}
}

void ds::ParsedClass::compileConstructor(ParseContext* context, ErrorContext* errors, ParsedFile* file)
{
	if (thisType->parent && !thisType->parent->allowDirectConstructorCall)
	{
		thisType->allowDirectConstructorCall = false;
	}

	for (auto& i : this->methods)
	{
		if (i->name != "new")
		{
			continue;
		}
		// do not pop the return value of the base constructor, so we still have
		// a pointer to this
		i->functionCode->addNew<BytecodeCallFunction>(this->constructor.getFullName());
	}
}

void ds::ParsedClass::compileMethods(ParseContext* context, ErrorContext* errors, ParsedFile* file)
{
	for (auto& i : this->methods)
	{
		i->compile(context, file, errors);
	}
}

void ds::ParsedClass::registerMethods(ParseContext* context)
{
	for (auto& i : this->methods)
	{
		i->registerFunction(context);
	}
}

void ds::ParsedClass::handleParentClass(BytecodeOffset& vTableIndex, ClassType* parent, ParseContext* context,
	ErrorContext* errors, ParsedFile* file)
{
	BytecodeOffset initialIndex = BytecodeOffset(context->virtualTable.size());

	std::vector<ds::ClassMethod*> sortedParentMethods;

	for (auto& i : parent->methods)
	{
		if (!i.second.function->isVirtual())
		{
			continue;
		}

		if (i.second.interfaceSource != nullptr)
		{
			continue;
		}

		sortedParentMethods.push_back(&i.second);
	}

	std::sort(sortedParentMethods.begin(), sortedParentMethods.end(), [](ds::ClassMethod* a, ds::ClassMethod* b) {
		return a->function->getVirtualOffset() < b->function->getVirtualOffset();
	});

	for (auto& m : sortedParentMethods)
	{
		bool found = false;

		for (auto& i : this->methods)
		{
			if (!i->isOverride || i->getShortName() != m->function->getShortName())
			{
				continue;
			}
			if (!Function::signaturesMatch(i, m->function))
			{
				errors->error(ErrorCode::parseInvalidOverride, i->name,
					"Function signatures of " + i->getFullName() + " and " +
						m->function->getFullName() + " do not match.\nExpected signature: " +
						m->function->getSignatureText() + "\nGot:                " + i->getSignatureText());
			}

			i->superFunction = m->function;
			context->virtualTable.push_back(i);
			i->vTableOffset = vTableIndex++;
			i->foundOverride = true;
			found = true;
			break;
		}
		if (found)
		{
			continue;
		}
		context->virtualTable.push_back(m->function);
		vTableIndex++;
	}
}

BytecodeOffset ds::ParsedClass::createInterfaceVTable(ClassType* interface, ClassType* originClass, ParseContext* context,
	ErrorContext* errors, ParsedFile* file)
{
	BytecodeOffset vTableIndex = 1;
	BytecodeOffset initialIndex = BytecodeOffset(context->virtualTable.size());

	context->virtualTable.push_back(usedDestructor);

	std::vector<ds::ClassMethod*> sortedInterfaceMethods;

	for (auto& i : interface->methods)
	{
		if (!i.second.function->isVirtual())
		{
			continue;
		}
		sortedInterfaceMethods.push_back(&i.second);
	}

	std::sort(sortedInterfaceMethods.begin(), sortedInterfaceMethods.end(),
		[](ds::ClassMethod* a, ds::ClassMethod* b) {
			return a->function->getVirtualOffset() < b->function->getVirtualOffset();
		});

	for (auto& m : sortedInterfaceMethods)
	{
		if (!m->function->isVirtual())
		{
			continue;
		}

		if (findInterfaceVTableEntry(interface, originClass, context, errors, m, vTableIndex))
		{
			continue;
		}

		context->virtualTable.push_back(m->function);
		vTableIndex++;
	}

	return initialIndex;
}

bool ds::ParsedClass::findInterfaceVTableEntry(ClassType* interface, ClassType* originClass, ParseContext* context,
	ErrorContext* errors, ClassMethod* baseMethod, BytecodeOffset& vTableEntry)
{
	for (auto& i : this->methods)
	{
		if (!i->isOverride || i->getShortName() != baseMethod->function->getShortName())
		{
			continue;
		}
		if (!Function::signaturesMatch(i, baseMethod->function))
		{
			errors->error(ErrorCode::parseInvalidOverride, i->name,
				"Function signatures of " + i->getFullName() + " and " +
					baseMethod->function->getFullName() + " do not match.\nExpected signature: " +
					baseMethod->function->getSignatureText() + "\nGot:                " + i->getSignatureText());
		}

		context->virtualTable.push_back(i);

		BinaryBuffer args;
		args.addValue<Int>(thisType->getInterfaceOffset(interface));
		args.addValue<Bool>(true);

		if (!i->foundOverride && i->functionCode)
		{
			i->functionCode->instructions.insert(i->functionCode->instructions.begin(),
				std::make_shared<BytecodeOperation>(BytecodeOp::castInterface, args));
		}
		i->superFunction = baseMethod->function;

		i->foundOverride = true;
		i->vTableOffset = vTableEntry++;
		i->inheritsGeneric = interface->isGeneric;
		return true;
	}

	if (originClass != thisType && thisType->parent && thisType->parent->languageClass)
	{
		return thisType->parent->languageClass->findInterfaceVTableEntry(interface, originClass, context, errors,
			baseMethod, vTableEntry);
	}

	return false;
}

ExpressionResult ds::ClassLifetimeFunction::compileCall(bool direct)
{
	ExpressionResult result;
	result.code.addNew<BytecodeCallFunction>(getFullName());
	result.type = parent->thisType;
	result.valid = true;
	return result;
}

std::vector<FunctionArgument> ds::ClassLifetimeFunction::getArguments()
{
	return {};
}

std::string ds::ClassLifetimeFunction::getShortName() const
{
	return getFullName();
}

std::string ds::ClassLifetimeFunction::getFullName() const
{
	return this->parent->classModule->name + "::" +
	       this->parent->name.string +
	       (this->isConstructor ? ".new.base" : ".delete.base");
}

bool ds::ClassLifetimeFunction::discardable() const
{
	return true;
}

ds::ParsedClass::~ParsedClass()
{
	clearMethods();
	delete thisType;
}

void ds::ParsedClass::clearMethods()
{
	this->constructor = ClassLifetimeFunction();
	this->baseDestructor = ClassLifetimeFunction();
	for (ParsedFunction* i : this->methods)
	{
		delete i;
	}
	methods.clear();
}

void ds::ParsedClass::registerType(ParseContext* context, ParsedFile* file)
{
	if (thisType)
	{
		file->fileModule->moduleTypes.insert({ name.string, thisType });
		return;
	}

	thisType = new ClassType();
	thisType->from = name;
	thisType->module = file->moduleName;
	thisType->name = name.string;
	thisType->nullable->name = name.string + "?";
	thisType->languageClass = this;
	thisType->applyName();
	thisType->nullable->applyName();
	thisType->isInterface = this->isInterface;
	if (file->fileModule)
		file->fileModule->moduleTypes.insert({ name.string, thisType });
}

void ds::ParsedClass::scanClass(ParseContext* context, ParsedFile* file)
{
	if (scanned)
	{
		return;
	}

#ifdef WITH_LANGUAGE_SERVICE
	ScannedFile* scanInfo = nullptr;

	if (context->service)
	{
		scanInfo = &context->service->files[file->name];
	}
#endif

	scanned = true;
	BytecodeOffset position = 0;
	std::vector<ClassMember> members;
	std::map<std::string, ClassMethod> methods;

	scanDerived(position, members, methods, context, file);

	this->classModule = file->fileModule;

#ifdef WITH_LANGUAGE_SERVICE
	if (scanInfo)
	{
		scanInfo->types.push_back(ScannedTypeUsage(this->name, thisType));
	}
#endif

	for (auto& m : this->members)
	{
		if (m.second.isDerived)
		{
			continue;
		}

		m.second.resolveAttributes(file, &context->errors);

#ifdef WITH_LANGUAGE_SERVICE
		if (scanInfo)
		{
			scanInfo->variables.push_back(
				ScannedVariable(&m.second, this->thisType, file, m.first));
		}
#endif

		members.push_back(ClassMember{
			.name = m.second.name,
			.offset = position,
			.type = m.second.type,
		});
		m.second.offset = position,
		position += m.second.type->size;
	}

	std::vector<Function*> constructors;

	for (auto& i : this->methods)
	{
		if (i->name == "new")
		{
			constructors.push_back(i);
		}
		else
		{
			auto found = methods.find(i->name.string);
			if (found != methods.end())
			{
				found->second = ClassMethod(i, found->second.interfaceSource);
			}
			else
			{
				methods.insert({ i->name.string, ClassMethod(i) });
			}
		}
	}

	constructor.parent = this;
	baseDestructor.parent = this;
	baseDestructor.isConstructor = false;
	thisType->members = members;
	thisType->methods = methods;
	thisType->classSize = position;
	thisType->baseConstructor = &this->constructor;
	thisType->destructor = this->usedDestructor;
	thisType->constructors = constructors;

	for (auto& m : this->methods)
	{
		m->resolveTypes(context, &context->errors);

#ifdef WITH_LANGUAGE_SERVICE
		if (scanInfo)
		{
			scanInfo->functions.push_back(ScannedFunctionUsage(m, m->name, ScannedFunctionUsage::Kind::functionDefinition,
				TokenPos(), m->docString ? m->docString->string : ""));
		}
#endif
	}
}

void ds::ParsedClass::fullCompile(ParseContext* context, ParsedFile* file)
{
	// TODO: build vtable offsets in scan phase?
	if (compiled)
	{
		return;
	}
	compiled = true;

	registerMethods(context);
#if WITH_LANGUAGE_SERVICE
	if (!context->service)
	{
		compile(context, &context->errors, file);
	}
	else
	{
		serviceCompile(context, &context->errors, file);
	}
#else
	compile(context, &context->errors, file);
#endif
	compileMethods(context, &context->errors, file);
}

void ds::ParsedClass::compile(ParseContext* context, ErrorContext* errors, ParsedFile* file)
{
	if (thisType->parent && thisType->parent->languageClass)
	{
		errors->currentFile = thisType->parent->languageClass->definitionFile->name;
		thisType->parent->languageClass->fullCompile(context, thisType->parent->languageClass->definitionFile);
	}
	errors->currentFile = file->name;

	compileDestructor(context, errors, file);

	this->thisType->vTableOffset = BytecodeOffset(context->virtualTable.size());
	BytecodeOffset vTableIndex = 1;
	context->virtualTable.push_back(usedDestructor);

	if (thisType->parent)
	{
		handleParentClass(vTableIndex, thisType->parent, context, errors, file);
	}

	for (auto& i : this->methods)
	{
		if (i->functionIsVirtual && !i->isOverride)
		{
			i->vTableOffset = vTableIndex++;
			context->virtualTable.push_back(i);
		}
	}

	compileBaseConstructor(context, errors, file);

	for (auto& i : this->methods)
	{
		if (!i->foundOverride && i->isOverride)
		{
			errors->error(ErrorCode::parseInvalidOverride, i->name,
				"Could not find any function that " + i->name.string + " can override.");
		}
	}
}

void ds::ParsedClass::scan(ErrorContext* errors, ParsedFile* file)
{
	this->members = this->builtInMembers;
	this->clearMethods();

	thisType->parent = nullptr;
	thisType->interfaces.clear();

	this->classStream.reset();
	this->usedDestructor = &baseDestructor;
	std::vector<AttribInfo> currentAttributes;
	while (scanLine(currentAttributes, errors, file))
	{
	}
}

BytecodeBuffer ds::ParsedClassMember::readValue() const
{
	BytecodeBuffer out;
	out.pushInt(offset);
	out.pushInt(type->size);

	out.addOperation(BytecodeOp::classMember);
	return out;
}

BytecodeBuffer ds::ParsedClassMember::writeValue() const
{
	BytecodeBuffer out;
	out.pushInt(offset);
	out.pushInt(type->size);

	out.addOperation(BytecodeOp::setClassMember);
	return out;
}
