#include "../header/main.hpp"
#include "../header/Solver.hpp"
#include "../header/tools/Helper.hpp"
#include "../header/datamodel/Instance.hpp"
#include "../header/datamodel/Heuristics.hpp"
#include "../header/datamodel/Semantics.hpp"
#include "../header/parsing/Parser.hpp"
#include "./parsing/ParserSimpleFormat.cpp"

#include <chrono>
#include <unistd.h>
#include <getopt.h>
#include <filesystem>
#include <fmt/core.h>
#include <optional>
#include <sys/resource.h>


using namespace std;

/**
 * Set by CMake from the project version, see the top level CMakeLists.txt
 */
#ifndef SETAFSOLVER_VERSION
#define SETAFSOLVER_VERSION "unknown"
#endif

/**
 * The exit code to be returned when the program arguments are invalid
 */
const int EXIT_CODE_ARGUMENTS = 1;

/**
 * The exit code to be returned when the program was interrupted by some signal other than alarm
 */

const int EXIT_CODE_SIGNALS = 2;

/**
 * The exit code to be returned when a problem occurred during parsing
 */
const int EXIT_CODE_PARSING = 4;

/**
 * The exit code to be returned when the program was interrupted by the timeout
 */
const int EXIT_CODE_TIMEOUT = 9;

/**
 * The exit code to be returned when the proof file could not be written
 */
const int EXIT_CODE_PROOF = 10;

/**
 * The exit code to be returned when writing to stdout fails
 */
const int EXIT_CODE_OUTPUT = 11;

/**
 * The exit code to be returned when something unexpected went wrong
 */
const int EXIT_CODE_UNEXPECTED = 20;

/**
 * The default heuristics used if the user did not select any 
 */
const char* const DEFAULT_HEURISTICS = "PathLength3";

/**
 * The default percentage of learned clauses that are forgotten every forget cycle
 */
const double DEFAULT_FORGET_PERCENTAGE = 0.5;

/**
 * The default factor by which the forget threshold grows per forget cycle
 */
const double DEFAULT_FORGET_GROWTH_RATE = 1;

/**
 * The default increase of the forget threshold per forget cycle as a multiple of the number of arguments
 */
const double DEFAULT_FORGET_GROWTH_INCREMENT = 2;

chrono::time_point<chrono::high_resolution_clock> startTime;
chrono::time_point<chrono::high_resolution_clock> firstModelTime;
double percentageSolved = 0;

unsigned long modelCount = 0;

/**
 * The path to the proof file or nullptr if no proof is written. Global, so that main can delete the file if an error occurs. Only set if the file did not exist, thus we never remove existing files.
 */
char* proofPath = nullptr;

/**
 * Deletes an incomplete or obsolete proof file, if the instance is satisfiable, or we got interrupted, given one was written.
 */
void removeProofFile()
{
	if (proofPath != nullptr)
		std::remove(proofPath);
}

/**
 * {@return The exit code based on the received signal or 0 if no signal has been received}
 */
int getSignalExitCode()
{
	switch (Helper::getSignalType())
	{
		case Helper::SignalType::None:
			return 0;
		case Helper::SignalType::Alarm:
			return EXIT_CODE_TIMEOUT;
		default:
			return EXIT_CODE_SIGNALS;
	}
}

int PrintSummary()
{
	chrono::time_point<chrono::high_resolution_clock> endTime = chrono::high_resolution_clock::now();
	struct rusage usageValues;
	if (getrusage(RUSAGE_SELF, &usageValues))
	{
		cout << "Failed to get the time usage" << endl;
		return EXIT_CODE_UNEXPECTED;
	}	

	switch (Helper::getSignalType())
	{
		case Helper::SignalType::Alarm:
			cout << "Interrupted by timeout" << endl;			
		break;
		case Helper::SignalType::Interrupt:
		case Helper::SignalType::Terminate:
			cout << "Interrupted by signal" << endl;		
		break;
		default:
			//No special message
			break;			
	}

	cout << "Finished." << endl << "Models found: " << modelCount << endl;
	if (modelCount != 0)
		printf("Runtime (s): %.3f (user: %.3f, system: %.3f, first Model: %.3f)\n", ((chrono::duration<double>)(endTime - startTime)).count(), (double)usageValues.ru_utime.tv_sec + (double)usageValues.ru_utime.tv_usec / (double)1000000, (double)usageValues.ru_stime.tv_sec + (double)usageValues.ru_stime.tv_usec / (double)1000000, ((chrono::duration<double>)(firstModelTime - startTime)).count());
	else
		printf("Runtime (s): %.3f (user: %.3f, system: %.3f)\n", ((chrono::duration<double>)(endTime - startTime)).count(), (double)usageValues.ru_utime.tv_sec + (double)usageValues.ru_utime.tv_usec / (double)1000000, (double)usageValues.ru_stime.tv_sec + (double)usageValues.ru_stime.tv_usec / (double)1000000);
	printf("Percentage solved: %.9f\n", percentageSolved * 100);
	return 0;
}

/**
 * Prints the usage of the solver
 */
void printUsage(char const* const program)
{
	cout << "GSAFSolver usage: " << program << " -i <instance file> [options]" << endl
		<< "  -s <semantics>   The semantics to use: Stable (default) or Admissible" << endl
		<< "  -d <file>        The description file" << endl
		<< "  -r <file>        The required arguments file" << endl
		<< "  -n <number>      The number of models to find, 0 for unlimited (default)" << endl
		<< "  -t <seconds>     The timeout in seconds" << endl
		<< "  -h <heuristics>  The heuristics to use: None, MaxOutDegree, MinInDegree, PathLength<n> or PathLengthModified<n> with n > 0 (default " << DEFAULT_HEURISTICS << ")" << endl
		<< "  -q               Quiet mode, does not print the models" << endl
		<< "  -c <file>        Writes a proof to this file if the instance does not admit any extensions" << endl
		<< "  -p <share>       The fraction of the learned clauses that are forgotten per forget cycle, from 0 to 1 (default " << DEFAULT_FORGET_PERCENTAGE << ")" << endl
		<< "  -g <factor>      The factor by which the forget threshold grows per forget cycle (default " << DEFAULT_FORGET_GROWTH_RATE << ")" << endl
		<< "  -a <increment>   The increase in the forget threshold per forget cycle as a multiple of the number of arguments (default " << DEFAULT_FORGET_GROWTH_INCREMENT << ")" << endl;
}

int parseAndSolve(int argc, char** argv)
{
	Semantics semantics;
	Heuristics heuristics = Heuristics::tryParse(DEFAULT_HEURISTICS).value();
	bool printModels = true;
	unsigned long numberOfModels = 0;
	double clauseLearningForgetPercentage = DEFAULT_FORGET_PERCENTAGE;
	double clauseLearningGrowthRate = DEFAULT_FORGET_GROWTH_RATE;
	double clauseLearningGrowthIncrement = DEFAULT_FORGET_GROWTH_INCREMENT;
	char* instancePath = nullptr, *descriptionPath = nullptr, *requiredArgumentsPath = nullptr;

	int c;	
	while ((c = getopt(argc, argv, "i:d:r:s:n:t:p:g:a:h:qc:")) != -1)
	{
		Helper::throwExceptionIfReceivedSignal();

		switch (c)
		{
			case 'i':
				instancePath = optarg;
				if (!filesystem::exists(instancePath))
				{
					cout << "The supplied instance does not exist" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;

			case 'd':
				descriptionPath = optarg;
				if (!filesystem::exists(descriptionPath))
				{
					cout << "The supplied description does not exist" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;

			case 'r':
				requiredArgumentsPath = optarg;
				if (!filesystem::exists(requiredArgumentsPath))
				{
					cout << "The supplied required arguments file does not exist" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;

			case 's':
				if (auto parsedSemantics = Semantics::tryParse(optarg))
					semantics = *parsedSemantics;
				else
				{
					cout << "The supplied semantics is not valid" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;

			case 'n':
				if (optional<unsigned long> parsedNumberOfModels = Helper::tryParseULong(string(optarg)))
					numberOfModels = *parsedNumberOfModels;
				else
				{
					cout << "The supplied number of models is invalid" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;

			case 't':
			{
				auto timeout = Helper::tryParseUInt(optarg);
				if (timeout.has_value() && *timeout > 0)
					alarm(*timeout);
				else
				{
					cout << "The supplied timeout is invalid" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;
			}

			case 'p':
			{
				auto percentage = Helper::tryParseDouble(string(optarg));
				if (percentage && *percentage >= 0 && *percentage <= 1)
					clauseLearningForgetPercentage = *percentage;
				else
				{
					cout << "The supplied clause learning forget percentage is invalid" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;
			}

			case 'g':
			{
				auto rate = Helper::tryParseDouble(string(optarg));
				if (rate && *rate >= 0)
					clauseLearningGrowthRate = *rate;
				else
				{
					cout << "The supplied clause learning growth rate is invalid" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;
			}

			case 'a':
			{
				auto increment = Helper::tryParseDouble(string(optarg));
				if (increment && *increment >= 0)
					clauseLearningGrowthIncrement = *increment;
				else
				{
					cout << "The supplied clause learning growth increment is invalid" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;
			}

			case 'q':
				printModels = false;
				break;

			case 'h':
				if (auto parsedHeuristics = Heuristics::tryParse(optarg))
					heuristics = *parsedHeuristics;
				else
				{
					cout << fmt::format("Unknown heuristics: {}", optarg) << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				break;
			case 'c':
				if (filesystem::exists(optarg))
				{
					cout << "The supplied proof file already exists" << endl;
					return EXIT_CODE_ARGUMENTS;
				}
				proofPath = optarg;
				break;

			case '?':
				printUsage(argv[0]);
				return EXIT_CODE_ARGUMENTS;
				
			default:
			{
				cout << "An unexpected error occurred while parsing the arguments" << endl;
				return EXIT_CODE_ARGUMENTS;
			}
		}
	}

	if (instancePath == nullptr)
	{
		cout << "No instance was provided" << endl;
		printUsage(argv[0]);
		return EXIT_CODE_ARGUMENTS;
	}

	auto parser = std::unique_ptr<Parser>{ nullptr };
	parser = std::make_unique<ParserSimpleFormat>(instancePath, descriptionPath, requiredArgumentsPath);

	Instance instance = parser->getInstance();
	
	std::unique_ptr<ofstream> proofFile;
	if (proofPath != nullptr)
	{
		proofFile = std::make_unique<ofstream>(proofPath, ios::out | ios::binary);
		if (proofFile->fail())
		{
			cout << "Failed to open proof file" << endl;
			return EXIT_CODE_ARGUMENTS;
		}		
		
		proofFile->exceptions(ios::failbit | ios::badbit);
	}
	

	switch (semantics.getType())
	{
		case Semantics::SemanticsType::stable: {
			Solver<Semantics::SemanticsType::stable> solver(instance, heuristics, firstModelTime, modelCount, percentageSolved, numberOfModels, printModels, clauseLearningForgetPercentage, clauseLearningGrowthRate, clauseLearningGrowthIncrement, proofFile);
			solver.solve();
			break;
		}
		case Semantics::SemanticsType::admissible: {
			Solver<Semantics::SemanticsType::admissible> solver(instance, heuristics, firstModelTime, modelCount, percentageSolved, numberOfModels, printModels, clauseLearningForgetPercentage, clauseLearningGrowthRate, clauseLearningGrowthIncrement, proofFile);
			solver.solve();
			break;
		}
	}
	
	if (proofPath != nullptr)
	{
		//Proofs are only written for UNSAT instances, not if the search was interrupted. We ignore errors while closing it as it gets deleted anyway
		bool const isComplete = modelCount == 0 && !Helper::receivedSignal();
		if (!isComplete)
			proofFile->exceptions(ios::goodbit);

		proofFile->close();
		if (!isComplete)
			removeProofFile();
	}

	return 0;
}

int main(int argc, char** argv)
{
	//Set a larger buffer for stdout to reduce the number of writes required for printing models. For terminals we keep the line buffering so that models appear as soon as they are found
	if (!isatty(fileno(stdout)))
		setvbuf(stdout, nullptr, _IOFBF, 1 << 16);

	cout << "Version " << SETAFSOLVER_VERSION << endl;

	int returnValue = 0;

	try
	{
		startTime = chrono::high_resolution_clock::now();
		Helper::registerSignalHandlers();
		returnValue = parseAndSolve(argc, argv);

		//The solver does not throw when it is interrupted by a signal. Therefore, we check the signal again to determine the exit code
		if (returnValue == 0)
			returnValue = getSignalExitCode();
	}
	catch (Parser::ParserException const& ex)
	{
		cout << ex.what() << endl;
		returnValue = EXIT_CODE_PARSING;		
	}
	catch (Helper::SignalReceivedException const&)
	{
		returnValue = getSignalExitCode();
	}
	catch (ios_base::failure const&)
	{
		//When an error occurs during writing of the proof file, we delete it		
		cout << "Failed to write the proof file" << endl;
		removeProofFile();
		returnValue = EXIT_CODE_PROOF;
	}
	catch (Helper::OutputException const&)
	{
		//An error occurred while writing to stdout
		removeProofFile();
		returnValue = EXIT_CODE_OUTPUT;
	}
	catch (exception const& ex)
	{
		cout << fmt::format("An unexpected error occurred: {}", ex.what()) << endl;		
		removeProofFile();
		returnValue = EXIT_CODE_UNEXPECTED;
	}	
	catch (...)
	{
		cout << "An unexpected error occurred" << endl;
		removeProofFile();
		returnValue = EXIT_CODE_UNEXPECTED;
	}

	//The summary is only printed if we started solving
	if (returnValue != EXIT_CODE_ARGUMENTS && returnValue != EXIT_CODE_PARSING)
		PrintSummary();

	//Writing to stdout fails without an exception -> check error state
	if (fflush(stdout) != 0 || ferror(stdout))
	{
		cerr << "Failed to write the output" << endl;
		if (returnValue == 0)
			returnValue = EXIT_CODE_OUTPUT;
	}

	return returnValue;
}
