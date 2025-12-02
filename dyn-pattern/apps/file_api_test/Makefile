default:
	cd file_api_test; make

clean:
	cd file_api_test; make clean

run:
	cd ../../os; make; cd ../bin; dlxsim -x os.dlx.obj -a -D F -u file_api_test.dlx.obj; ee469_fixterminal
