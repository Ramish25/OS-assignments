#ifndef _SYSCALL_H
#define _SYSCALL_H
//*****************************************************************************
//*
//*  @file		syscall.h
//*  @author    Abdul Rafay (abdul.rafay@lums.edu.pk)
//*  @brief		System call interface header file
//*  @version	
//*
//****************************************************************************/
//-----------------------------------------------------------------------------
// 		REQUIRED HEADERS
//-----------------------------------------------------------------------------

#include <stddef.h>
#include <stdint.h>

// Forward declaration for interrupt context
struct interrupt_context;
typedef struct interrupt_context interrupt_context_t;

//-----------------------------------------------------------------------------
// 		INTERFACE DEFINES/TYPES
//-----------------------------------------------------------------------------

//! enum to define syscall numbers
typedef enum {

	SYSCALL_READ = 0,   //? syscall number for read: 0
	SYSCALL_WRITE,      //? syscall number for write: 1
	SYSCALL_FORK,       //? syscall number for fork: 2

	/* REST will be added as the project progresses */
	
} syscall_nr;

//! System call vector number (interrupt 0x80)
#define SYSCALL_VECTOR 0x80

//-----------------------------------------------------------------------------
// 		INTERFACE DATA STRUCTURES
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
// 		INTERFACE FUNCTION PROTOTYPES
//-----------------------------------------------------------------------------

//! initialize the system's syscall interface
void syscall_init (void);

//! system call interrupt handler
void syscall_handler(interrupt_context_t* context);

//! User-space system call wrappers
uint32_t read(char* buffer, uint32_t size);
uint32_t write(const char* buffer, uint32_t size);

//*****************************************************************************
//**
//** 	END _[filename]
//**
//*****************************************************************************
#endif //! _SYSCALL_H