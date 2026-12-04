#pragma once

//For debugging purposes
//#define TRACE

/**
 * Represents the sign of an argument, either assigned to it or as occurring in a clause
 */
using Sign = signed char;

/**
 * Used for the IDs of Arguments and Clauses
 */
using ID = unsigned long;

/**
 * Used for decision levels
 */
using DL = unsigned long;

/**
 * A member of a clause, packed closely for better cache locality into 32 bits as 2 * id + (1 if the sign is -1)
 */
using Lit = unsigned int;