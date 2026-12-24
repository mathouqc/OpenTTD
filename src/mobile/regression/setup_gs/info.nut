/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/* mobile-ui fork: builds the bus line in the mobile_actions test save. See make_test_save.ps1. */

class MobileActionsSetup extends GSInfo {
	function GetAuthor()      { return "mobile-ui fork"; }
	function GetName()        { return "MobileActionsSetup"; }
	function GetShortName()   { return "MOAS"; }
	function GetDescription() { return "Builds a bus line for company 0, for the mobile_actions test save."; }
	function GetVersion()     { return 1; }
	function GetAPIVersion()  { return "16"; }
	function GetDate()        { return "2026-12-24"; }
	function CreateInstance() { return "MobileActionsSetup"; }
}

RegisterGS(MobileActionsSetup());
