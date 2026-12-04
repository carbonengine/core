// Copyright © 2014 CCP ehf.


#include "include/CcpFileUtils.h"
#include "include/StringConversions.h"
#include "include/CcpSecureCrt.h"

#include <stdlib.h>
#include <filesystem>
#include <type_traits>

#if _WIN32
#else
#include <errno.h>
#if __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#if _POSIX_VERSION
	#include <sys/file.h>
	#include <sys/types.h>
	#include <sys/stat.h>
#endif

int ConvertOpenMode(const CcpOpenMode mode)
{
	int flags = 0;

#if _POSIX_VERSION
	switch( mode )
	{
	case CCP_OM_READONLY:
		flags = O_RDONLY;
		break;

	case CCP_OM_READWRITE:
		flags = O_CREAT | O_RDWR;
		break;
	}
#elif _WIN32
	switch(mode)
	{
	case CCP_OM_READONLY:
		flags = _O_RDONLY;
		break;

	case CCP_OM_READWRITE:
		flags = _O_CREAT | _O_RDWR;
		break;
	}
#else
	#error "ConvertOpenMode is not implemented"
#endif

	return flags;
}

#if !__linux__
int ConvertShareMode(const CcpShareMode shareMode)
{
	int flags = 0;

#if __APPLE__
	switch( shareMode )
	{
	case CCP_SM_NOSHARING:
		flags = O_EXLOCK;
		break;

	case CCP_SM_READSHARING:
		flags = O_SHLOCK;
		break;

	case CCP_SM_RWSHARING:
		flags = 0;
		break;
	}
#elif _WIN32
	switch( shareMode )
	{
	case CCP_SM_NOSHARING:
		flags = _SH_DENYRW;
		break;

	case CCP_SM_READSHARING:
		flags = _SH_DENYWR;
		break;

	case CCP_SM_RWSHARING:
		flags = _SH_DENYNO;
		break;
	}
#else
	#error "ConvertShareMode is not implemented"
#endif

	return flags;
}
#else
inline int AcquireLock(const int fd, const CcpShareMode mode)
{
	if (mode == CCP_SM_RWSHARING)
	{
		return fd;
	}

	const auto flag = mode == CCP_SM_NOSHARING ? LOCK_EX | LOCK_NB : LOCK_SH;
	if (flock(fd, flag) != 0)
	{
		close(fd);
		return -1;
	}

	return fd;
}
#endif


int CcpOpenFile(const wchar_t* filename, CcpOpenMode mode, CcpShareMode shareMode)
{
	int fd;

	auto openFlags = ConvertOpenMode(mode);
#if !__linux__
	const auto shareFlags = ConvertShareMode(shareMode);
#endif

#if _POSIX_VERSION
	constexpr auto permissionFlags = S_IRUSR | S_IWUSR;
	openFlags |= O_NONBLOCK;
#if __APPLE__
	fd = open( CW2A( filename ), openFlags | shareFlags, permissionFlags);
#else
	fd = open( CW2A( filename ), openFlags, permissionFlags);
#endif
	if (fd == -1)
	{
		return -1;
	}
#if __linux__
	if (AcquireLock(fd, shareMode) == -1)
	{
		return -1;
	};
#endif

#elif _WIN32
	constexpr auto permissionFlags = _S_IREAD | _S_IWRITE;
	openFlags |= _O_BINARY;
	_wsopen_s(&fd, filename, openFlags, shareFlags, permissionFlags);
#else
	#error "CcpOpenFile is not implemented"
#endif

	return fd;
}

int CcpCreateFile(const wchar_t* filename, CcpShareMode shareMode)
{
	int fd;

#if !__linux__
	const int shareFlags = ConvertShareMode(shareMode);
#endif

#if _POSIX_VERSION
	constexpr auto permissionFlags = S_IRUSR | S_IWUSR;
#if __APPLE__
	constexpr auto openFlags = O_CREAT | O_TRUNC | O_RDWR | O_NONBLOCK;
	fd = open(CW2A( filename ), openFlags | shareFlags, permissionFlags);
#else
	constexpr auto openFlags = O_CREAT | O_RDWR | O_NONBLOCK;
	fd = open(CW2A( filename ), openFlags, permissionFlags);
#endif
	if (fd == -1)
	{
		return -1;
	}
#if __linux__
	if (AcquireLock(fd, shareMode) == -1)
	{
		return -1;
	}

	// Postpone file truncation after lock is acquired to match behavior on other platforms
	if (ftruncate(fd, 0) == -1)
	{
		close(fd);
		return -1;
	}
#endif

#elif _WIN32
	constexpr auto openFlags = _O_CREAT | _O_TRUNC | O_RDWR | _O_BINARY;
	constexpr auto permissionFlags = _S_IREAD | _S_IWRITE;

	_wsopen_s(&fd, filename, openFlags, shareFlags, permissionFlags);
#else
	#error "CcpCreateFile is not implemented"
#endif

	return fd;
}

std::wstring CcpExecutablePath()
{
	std::wstring result;
	result.reserve(CCP_MAX_PATH);

#if __APPLE__
	std::vector<char> tmp(CCP_MAX_PATH);
	uint32_t size = uint32_t(tmp.size());
	if(_NSGetExecutablePath( &tmp[0], &size ) < 0)
	{
		tmp.resize(size);
		_NSGetExecutablePath(&tmp[0], &size);
	}

	char actualpath [PATH_MAX];
	char* path = realpath(&tmp[0], actualpath);
	result = CA2W( actualpath );
#elif __linux__
	char buffer[PATH_MAX];
	if(const auto length = readlink("/proc/self/exe", buffer, sizeof( buffer ) - 1 ); length > 0)
	{
		buffer[length] = '\0';
		result = CA2W(buffer);
	}
#elif _WIN32
	std::vector<wchar_t> tmp(CCP_MAX_PATH);
	while(GetModuleFileNameW(nullptr, &tmp[0], static_cast<DWORD>(tmp.size())) == tmp.size())
	{
		tmp.resize(tmp.size()*2);
	}

	result = tmp.data();
#else
	#error "CcpExecutablePath is not implemented"
#endif

	return result;
}

#ifdef _WIN32
void CcpCloseFile( int fd )
{
	_close( fd );
}

ssize_t CcpReadFromFile( int fd, void* buf, size_t numBytes )
{
	return _read( fd, buf, (unsigned int)numBytes );
}

ssize_t CcpWriteToFile( int fd, const void* buf, size_t numBytes )
{
	return _write( fd, buf, (unsigned int)numBytes );
}

off_t CcpLseek( int fd, off_t offset, int whence )
{
	return _lseek( fd, offset, whence );
}

off_t CcpTell( int fd )
{
	return _tell( fd );
}

#elif _POSIX_VERSION
int CcpCreateFile( const wchar_t* filename )
{
	int fd = open( CW2A( filename ), O_CREAT | O_TRUNC | O_RDWR, S_IRUSR | S_IWUSR );

	return fd;
}

void CcpCloseFile( int fd )
{
	close( fd );
}

ssize_t CcpReadFromFile( int fd, void* buf, size_t numBytes )
{
	return read( fd, buf, (unsigned int)numBytes );
}

ssize_t CcpWriteToFile( int fd, const void* buf, size_t numBytes )
{
	return write( fd, buf, (unsigned int)numBytes );
}

off_t CcpLseek( int fd, off_t offset, int whence )
{
	return lseek( fd, offset, whence );
}

off_t CcpTell( int fd )
{
	return lseek( fd, 0, SEEK_CUR );
}
#endif

bool CcpRenameFile( const std::wstring& src, const std::wstring& dst )
{
#ifdef _WIN32
	wchar_t srcBuffer[CCP_MAX_PATH];
	wchar_t dstBuffer[CCP_MAX_PATH];
	GetFullPathNameW( src.c_str(), CCP_MAX_PATH, srcBuffer, NULL );
	GetFullPathNameW( dst.c_str(), CCP_MAX_PATH, dstBuffer, NULL );

	if( !MoveFileW( srcBuffer, dstBuffer ) )
	{
		return false;
	}
#else
	if( rename( CW2A( src.c_str() ), CW2A( dst.c_str() ) ) )
	{
		return false;
	}
#endif
	return true;
}

namespace
{
// A path is stored as UTF-16 on Windows and as narrow bytes on POSIX.
// Pass wide strings straight through when the path stores wchar_t; otherwise
// convert to UTF-8 ourselves rather than use std::filesystem's own wchar_t
// conversion, which depends on the locale in libstdc++.
constexpr bool PathIsWide = std::is_same_v<std::filesystem::path::value_type, wchar_t>;

std::filesystem::path ToPath( const std::wstring& s )
{
	if constexpr( PathIsWide )
	{
		return std::filesystem::path( s );
	}
	else
	{
		return std::filesystem::path( WideToUTF8( s ) );
	}
}

// Returns the path as a wide string with '/' separators.
std::wstring FromPath( const std::filesystem::path& p )
{
	if constexpr( PathIsWide )
	{
		return p.generic_wstring();
	}
	else
	{
		return UTF8ToWide( p.generic_string() );
	}
}
}

// Returns true iff name is the path of an existing file or directory.
bool CcpIsPathExistingFile( const std::wstring& name )
{
	std::error_code ec;
	return std::filesystem::exists( ToPath( name ), ec );
}

// Returns true iff name is the path of an existing file or directory.
// absName receives the absolute, normalized path with '/' separators,
// whether or not the path exists. It is left untouched if name is empty.
bool CcpIsPathExistingFile( const std::wstring& name, std::wstring& absName )
{
	// std::filesystem::absolute( "" ) is implementation-defined: libc++ returns
	// the current directory, MSVC reports an error. Reject it explicitly.
	if( name.empty() )
	{
		return false;
	}

	std::error_code ec;
	const auto path = std::filesystem::absolute( ToPath( name ), ec ).lexically_normal();
	if( ec )
	{
		return false;
	}

	// Check the normalized path so that '..' is resolved lexically on every
	// platform, as GetFullPathNameW does on Windows.
	absName = FromPath( path );
	return std::filesystem::exists( path, ec );
}

// Adds the names of the entries in directory to results, excluding '.' and '..'.
// Adds nothing if directory does not exist or cannot be read.
void CcpGetDirectoryContents( const std::wstring& directory, std::set<std::wstring>& results )
{
	std::error_code ec;
	for( std::filesystem::directory_iterator it( ToPath( directory ), ec ), end; !ec && it != end; it.increment( ec ) )
	{
		results.insert( FromPath( it->path().filename() ) );
	}
}

#ifdef _WIN32
std::wstring CcpGetAbsolutePath( const std::wstring& name )
{
	std::wstring absName;
	wchar_t buffer[CCP_MAX_PATH];
	DWORD len = GetFullPathNameW( name.c_str(), CCP_MAX_PATH, buffer, NULL );
	if( len > 0 )
	{
		absName = buffer;
		std::replace( absName.begin(), absName.end(), L'\\', L'/' );
	}
	return absName;
}

bool CcpIsPathDirectory( const wchar_t* name )
{
	DWORD attr = GetFileAttributesW( name );
	if( attr == INVALID_FILE_ATTRIBUTES )
	{
		return false;
	}
	else
	{
		return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
	}
}

bool CcpIsPathRelative( const wchar_t* name )
{
    return PathIsRelativeW( name ) != 0;
}

std::wstring CcpGetCurrentWorkingDirectory()
{
	std::wstring result;

	wchar_t cwdBuffer[CCP_MAX_PATH];
	int cdRes = GetCurrentDirectoryW( CCP_MAX_PATH, cwdBuffer );
	if( cdRes > 0 )
	{
		result = cwdBuffer;
		std::replace( result.begin(), result.end(), L'\\', L'/' );
	}
	else
	{
		CCP_LOGERR( "Couldn't get current directory (%d, %d)", cdRes, GetLastError() );
	}
	return result;
}


void CcpRemoveFile( const std::wstring& filename )
{
	BOOL res = DeleteFileW( filename.c_str() );
	if(res == FALSE)
	{
		CCP_LOGERR("Couldn't delete file %S - %d", filename.c_str(), GetLastError());
	}
}
#else

namespace
{

void AbsPath( const char* path, char* realPath )
{
	char src[PATH_MAX];
	if( path[0] != '/' )
	{
		// If not an absolute path, we need to prepend current
		// working directory
		if( !getcwd( src, sizeof( src ) ) )
		{
			strcpy( realPath, path );
			return;
		}

		auto len = strlen( src );
		if( len > 0 && path[0] != 0 && src[len - 1] != '/' )
		{
			src[len] = '/';
			src[len + 1] = 0;
		}
		strcat( src, path );
	}
	else
	{
		strcpy( src, path );
	}

	// Collect leading slashes: there can be at most 2 of them.
	// All the others should be eaten up
	auto start = src;
	size_t initialSlashes = 0;
	while( *start == '/' )
	{
		++initialSlashes;
		++start;
		if( initialSlashes == 2 )
		{
			break;
		}
	}

	// Split the path by slashes
	auto end = start;
	std::vector<std::pair<char*, char*>> comps;
	while( true )
	{
		if( *end == '/' || *end == 0 )
		{
			// Empty comopnents (like in //) and . are ignored
			if( start != end && ( end - start != 1 || *start != '.' ) )
			{
				// If the component is .., pop the previous component
				if( end - start == 2 && start[0] == '.' && start[1] == '.' )
				{
					if( !comps.empty() )
					{
						comps.pop_back();
					}
				}
				else
				{
					comps.push_back( std::make_pair( start, end ) );
				}
			}
			if( *end == 0 )
			{
				break;
			}
			else
			{
				start = end + 1;
			}
		}
		++end;
	}

	// Put initial slashes back in
	end = realPath;
	for( size_t i = 0; i < initialSlashes; ++i )
	{
		*end = '/';
		++end;
	}

	// Join path components
	for( size_t i = 0; i < comps.size(); ++i )
	{
		if( i )
		{
			*end = '/';
			++end;
		}
		auto len = comps[i].second - comps[i].first;
		strncpy( end, comps[i].first, len );
		end += len;
	}
	*end = 0;
}

}

std::wstring CcpGetAbsolutePath( const std::wstring& name )
{
	if( name.empty() )
	{
		return L"";
	}
	auto nameA = CW2A( name.c_str() );
	char buffer[PATH_MAX];
	strcpy_s( buffer, nameA );
	AbsPath( CW2A( name.c_str() ), buffer );
    std::wstring absName = std::wstring( CA2W( buffer ) );
    if( CcpIsPathDirectory( absName.c_str() ) && !absName.empty() && absName[absName.length() - 1] != L'/' )
    {
        absName += L"/";
    }
    return absName;
}

bool CcpIsPathDirectory( const wchar_t* name )
{
	std::string nameA = (const char*)CW2A( name );
	struct stat statData;
	int statResult = stat( nameA.c_str(), &statData );

	if( statResult == 0 )
	{
		return S_ISDIR( statData.st_mode );
	}
	else
	{
		return false;
	}
}

bool CcpIsPathRelative( const wchar_t* name )
{
    return name && name[0] != L'/';
}

std::wstring CcpGetCurrentWorkingDirectory()
{
	std::wstring result;

	static const int BUFFER_SIZE = 1024;
	char cwdBuffer[BUFFER_SIZE];
	if( getcwd( cwdBuffer, BUFFER_SIZE ) )
	{
		result = (const wchar_t*)CA2W( cwdBuffer );
	}
	else
	{
		CCP_LOGERR( "Couldn't get current directory (%d)", errno );
	}

	return result;
}


void CcpRemoveFile( const std::wstring& filename )
{
	std::string name = (const char*)CW2A( filename.c_str() );
	remove( name.c_str() );
}
#endif
